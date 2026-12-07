#include "./test_lib/test_utils.hpp"
#include "./test_lib/test_helpers_tree.hpp"
#include "./test_lib/tree_and_ints.hpp"
#ifndef RYML_SINGLE_HEADER
#include <c4/yml/parse_engine.def.hpp>
#include <c4/yml/emit.hpp>
#endif
#ifndef RYML_SINGLE_HEADER
#include "c4/yml/parse.hpp"
#include "c4/yml/parse_engine.hpp"
#include "c4/yml/parse_engine.def.hpp"
#include "c4/yml/event_handler_tree.hpp"
#endif

C4_SUPPRESS_WARNING_GCC_CLANG_PUSH
C4_SUPPRESS_WARNING_GCC("-Wuseless-cast")
C4_SUPPRESS_WARNING_GCC_CLANG("-Wold-style-cast")

RYML_DEFINE_TEST_MAIN()

namespace c4 {
namespace yml {

struct dquoted_case
{
    csubstr input, output;
};


// double quoted filtering can result in an output larger than the input.
// so we ensure adequate test coverage by using different sizes.
// we also test cases where the destination string is not large
// enough to accomodate the filtered string.

/** when filtering from src to dst, specifying the dst sz is enough to
 * cover the different cases */
void test_filter_src_dst(csubstr input, csubstr expected, size_t dst_sz)
{
    RYML_TRACE_FMT("\nstr=[{}]~~~{}~~~\nexp=[{}]~~~{}~~~\nsz={}", input.len, input, expected.len, expected, dst_sz);
    // fill the dst buffer with a ref char to ensure there is no
    // write overflow.
    const size_t actual_sz = size_t(30) + (dst_sz > expected.len ? dst_sz : expected.len);
    std::string subject_;
    subject_.resize(actual_sz);
    const substr full = to_substr(subject_);
    // fill the canary region
    const char refchar = '`';
    full.sub(dst_sz).fill(refchar);
    // filter now
    const substr dst = full.first(dst_sz);
    Parser::handler_type event_handler = {};
    Parser proc(&event_handler);
    FilterResult result = proc.filter_scalar_dquoted(input, dst);
    // check the result
    EXPECT_EQ(result.required_len(), expected.len);
    if(result.valid())
    {
        const csubstr out = result.get();
        RYML_TRACE_FMT("\nout=[{}]~~~{}~~~", out.len, out);
        RYML_TRACE_FMT("\nout.str=[{}]{}\ndst.str=[{}]{}", out.len,(void const*)out.str, dst.len,(void const*)dst.str);
        EXPECT_TRUE(out.is_sub(dst));
        EXPECT_EQ(out, expected);
        // check the fill character in the canary region
        EXPECT_GT(full.sub(dst_sz).len, 0u);
    }
    EXPECT_EQ(full.sub(dst_sz).first_not_of(refchar), csubstr::npos);
}


void test_filter_inplace(csubstr input, csubstr expected, csubstr leading_input, csubstr leading_expected)
{
    // fill the dst buffer with a ref char to ensure there is no
    // write overflow.
    const size_t input_sz = leading_input.len + input.len;
    const size_t expected_sz = leading_expected.len + expected.len;
    const size_t max_sz = (input_sz > expected_sz ? input_sz : expected_sz);
    const size_t full_sz = max_sz + size_t(30);
    std::string expected_(leading_expected.str, leading_expected.len);
    expected_ += std::string(expected.str, expected.len);
    RYML_TRACE_FMT("\ninp=[{}]~~~{}~~~\nexp=[{}]~~~{}~~~\nlead=[{}]~~~{}~~~\nlead_exp=[{}]~~~{}~~~\nmax_sz={}", input.len, input, expected.len, expected, leading_input.len, leading_input, leading_expected.len, leading_expected, max_sz);
    auto run = [&](size_t cap){
        // create the string
        std::string subject_(leading_input.str, leading_input.len);
        subject_.append(input.str, input.len);
        std::string subject_2 = subject_;
        subject_.resize(full_sz);
        // fill the canary region
        const char refchar = '`';
        const substr full = to_substr(subject_);
        full.sub(max_sz).fill(refchar);
        substr dst = full.first(input_sz);
        // filter now
        Parser::handler_type event_handler1 = {};
        Parser parser1(&event_handler1);
        FilterResultMidExtending result = parser1.filter_scalar_dquoted_in_place(dst, cap);
        Parser::handler_type event_handler2 = {};
        Parser parser2(&event_handler2);
        Tree tree = parse_in_arena(&parser2, "file", "# set the tree in the parser");
        ASSERT_EQ(parser2.m_evt_handler, &event_handler2);
        parser2.m_evt_handler->m_tree = &tree;
        csubstr sresult = parser2._filter_scalar_dquot(to_substr(subject_2));
        EXPECT_GE(result.required_len(), expected_sz);
        EXPECT_EQ(sresult.len, result.str.len);
        if(result.valid())
        {
            const csubstr out = result.get();
            EXPECT_EQ(out, expected_);
            EXPECT_EQ(sresult, expected_);
            EXPECT_EQ(sresult, out);
            // check the fill character in the canary region.
            EXPECT_GT(full.sub(max_sz).len, 0u);
            EXPECT_EQ(full.first_not_of(refchar, max_sz), csubstr::npos);
        }
    };
    if(input_sz >= expected_sz)
    {
        RYML_TRACE_FMT("all good: input_sz={} >= expected_sz={}", input_sz, expected_sz);
        run(input_sz);
    }
    else // input_sz < expected_sz
    {
        RYML_TRACE_FMT("expanding: input_sz={} < expected_sz={}", input_sz, expected_sz);
        {
            RYML_TRACE_FMT("expanding.1: up to larger expected_sz={}", expected_sz);
            run(expected_sz);
        }
        // there is no room to filter if we pass input_sz as the capacity.
        {
            RYML_TRACE_FMT("expanding.2: up to smaller input_sz={}", input_sz);
            run(input_sz);
        }
    }
}


//-----------------------------------------------------------------------------

// some strings cannot be portably declared in double quotes in C++,
// so we use this helper macro, which creates an char array and
// associated csubstr.
#define DECLARE_CSUBSTR_FROM_CHAR_ARR(name, ...) \
    const char name##_[] = { __VA_ARGS__ }; \
    csubstr name = {name##_, C4_COUNTOF(name##_)}

C4_SUPPRESS_WARNING_MSVC_WITH_PUSH(4566) // 4566: character represented by universal-character-name '\u263A' cannot be represented in the current code page (1252)

DECLARE_CSUBSTR_FROM_CHAR_ARR(dqescparsed,
         '\\',
         '"',
         '\n',
         '\r',
         '\t',
         '\t',
         '/',
         ' ',
         '\0',
         '\b',
         '\f',
         '\a',
         '\v',
         INT8_C(0x1b),
          // \_
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x60, 0xa0),
         // \N
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x7b, 0x85),
         // \L
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x58, 0xa8),
         // \P
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x57, 0xa9),
    );
DECLARE_CSUBSTR_FROM_CHAR_ARR(dqesc_underscore,
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x60, 0xa0),
    );
DECLARE_CSUBSTR_FROM_CHAR_ARR(dqesc_underscore2,
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x60, 0xa0),
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x60, 0xa0),
    );
DECLARE_CSUBSTR_FROM_CHAR_ARR(dqesc_underscore3,
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x60, 0xa0),
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x60, 0xa0),
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x60, 0xa0),
    );
DECLARE_CSUBSTR_FROM_CHAR_ARR(dqesc_underscore4,
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x60, 0xa0),
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x60, 0xa0),
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x60, 0xa0),
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x60, 0xa0),
    );
DECLARE_CSUBSTR_FROM_CHAR_ARR(dqesc_N,
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x7b, 0x85),
    );
DECLARE_CSUBSTR_FROM_CHAR_ARR(dqesc_N2,
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x7b, 0x85),
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x7b, 0x85),
    );
DECLARE_CSUBSTR_FROM_CHAR_ARR(dqesc_N3,
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x7b, 0x85),
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x7b, 0x85),
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x7b, 0x85),
    );
DECLARE_CSUBSTR_FROM_CHAR_ARR(dqesc_N4,
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x7b, 0x85),
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x7b, 0x85),
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x7b, 0x85),
         RYML_CHCONST_(-0x3e, 0xc2), RYML_CHCONST_(-0x7b, 0x85),
    );
DECLARE_CSUBSTR_FROM_CHAR_ARR(dqesc_L,
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x58, 0xa8),
    );
DECLARE_CSUBSTR_FROM_CHAR_ARR(dqesc_L2,
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x58, 0xa8),
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x58, 0xa8),
    );
DECLARE_CSUBSTR_FROM_CHAR_ARR(dqesc_L3,
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x58, 0xa8),
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x58, 0xa8),
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x58, 0xa8),
    );
DECLARE_CSUBSTR_FROM_CHAR_ARR(dqesc_L4,
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x58, 0xa8),
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x58, 0xa8),
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x58, 0xa8),
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x58, 0xa8),
    );
DECLARE_CSUBSTR_FROM_CHAR_ARR(dqesc_P,
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x57, 0xa9),
    );
DECLARE_CSUBSTR_FROM_CHAR_ARR(dqesc_P2,
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x57, 0xa9),
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x57, 0xa9),
    );
DECLARE_CSUBSTR_FROM_CHAR_ARR(dqesc_P3,
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x57, 0xa9),
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x57, 0xa9),
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x57, 0xa9),
    );
DECLARE_CSUBSTR_FROM_CHAR_ARR(dqesc_P4,
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x57, 0xa9),
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x57, 0xa9),
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x57, 0xa9),
         RYML_CHCONST_(-0x1e, 0xe2), RYML_CHCONST_(-0x80, 0x80), RYML_CHCONST_(-0x57, 0xa9),
    );

// declare double quoted test cases
dquoted_case test_cases_filter[] = {
    #define dqc(input, ...) dquoted_case{csubstr(input), csubstr(__VA_ARGS__)}
    // 0
    dqc("", ""),
    dqc(" ", " "),
    dqc("  ", "  "),
    dqc("   ", "   "),
    dqc("    ", "    "),
    // 5
    dqc("foo", "foo"),
    dqc("foo bar", "foo bar"),
    dqc("1 leading\n   \\ttab", "1 leading \ttab"),
    dqc("2 leading\n    \\	tab", "2 leading \ttab"),
    dqc("3 leading\n    	tab", "3 leading tab"),
    // 10
    dqc("4 leading\n    \\t  tab", "4 leading \t  tab"),
    dqc("5 leading\n    \\	  tab", "5 leading \t  tab"),
    dqc("6 leading\n    	  tab", "6 leading tab"),
    dqc("Empty line\n\n  as a line feed", "Empty line\nas a line feed"),
    dqc(R"(foo\nbar:baz\tx \\$%^&*()x)", "foo\nbar:baz\tx \\$%^&*()x"),
    // 15
    dqc(R"(\)", ""),
    dqc(R"(\\)", "\\"),
    dqc(R"(\\\)", "\\"),
    dqc(R"(\\\\)", "\\\\"),
    dqc(R"(\\\\\)", "\\\\"),
    // 20
    dqc(R"(\	)", "\t"),
    dqc(R"(\t)", "\t"),
    dqc(R"(\ )", " "),
    dqc(R"(\\ )", "\\ "),
    dqc(R"(\")", "\""),
    // 25
    dqc(R"(\"\")", "\"\""),
    dqc(R"(\n)", "\n"),
    dqc(R"(\r)", "\r"),
    dqc(R"(\t)", "\t"),
    dqc(R"(\0)", "\0"),
    // 30
    dqc(R"(\b)", "\b"),
    dqc(R"(\f)", "\f"),
    dqc(R"(\a)", "\a"),
    dqc(R"(\v)", "\v"),
    dqc(R"(\e)", "\x1b"),
    // 35
    dqc(R"(\_)", dqesc_underscore),
    dqc(R"(\_\_)", dqesc_underscore2),
    dqc(R"(\_\_\_)", dqesc_underscore3),
    dqc(R"(\_\_\_\_)", dqesc_underscore4),
    dqc(R"(\N)", dqesc_N),
    // 40
    dqc(R"(\N\N)", dqesc_N2),
    dqc(R"(\N\N\N)", dqesc_N3),
    dqc(R"(\N\N\N\N)", dqesc_N4),
    dqc(R"(\L)", dqesc_L),
    dqc(R"(\L\L)", dqesc_L2),
    // 45
    dqc(R"(\L\L\L)", dqesc_L3),
    dqc(R"(\L\L\L\L)", dqesc_L4),
    dqc(R"(\P)", dqesc_P),
    dqc(R"(\P\P)", dqesc_P2),
    dqc(R"(\P\P\P)", dqesc_P3),
    // 50
    dqc(R"(\P\P\P\P)", dqesc_P4),
    dqc(R"(\\\"\n\r\t\	\/\ \0\b\f\a\v\e\_\N\L\P)", dqescparsed),
    dqc(R"(\xE4)", R"(ä)"),
    dqc(R"(\xD7)", R"(×)"),
    dqc(R"(\xA9)", R"(©)"),
    // 55
    dqc(R"(\xB5)", R"(µ)"),
    dqc(R"(\xF7)", R"(÷)"),
    dqc(R"(\u263A)", R"(☺)"),
    dqc(R"(\u263a)", R"(☺)"),
    dqc(R"(\u2705)", R"(✅)"),
    // 60
    dqc(R"(\u2705\u2705)", R"(✅✅)"),
    dqc(R"(\u2705\u2705\u2705)", R"(✅✅✅)"),
    dqc(R"(\u2705\u2705\u2705\u2705)", R"(✅✅✅✅)"),
    dqc(R"(\U0001D11E)", R"(𝄞)"),
    dqc(R"(\U0001d11e)", R"(𝄞)"),
    // 65
    dqc(R"(\U0001d11e\U0001D11E)", R"(𝄞𝄞)"),
    dqc(R"(\U0001d11e\U0001D11E\U0001D11E)", R"(𝄞𝄞𝄞)"),
    dqc(R"(\U0001d11e\U0001D11E\U0001D11E\U0001D11E)", R"(𝄞𝄞𝄞𝄞)"),
    dqc(R"(\u263A\u2705\U0001D11E)", R"(☺✅𝄞)"),
    dqc(R"(\b1998\t1999\t2000\n)", "\b1998\t1999\t2000\n"),
    // 70
    dqc(R"(\x0d\x0a is \r\n)", "\r\n is \r\n"),
    dqc("\n  foo\n\n    bar\n\n  baz\n", " foo\nbar\nbaz "),
    dqc(" 1st non-empty\n\n 2nd non-empty \n 3rd non-empty ", " 1st non-empty\n2nd non-empty 3rd non-empty "),
    dqc(" 1st non-empty\n\n 2nd non-empty \n	3rd non-empty ", " 1st non-empty\n2nd non-empty 3rd non-empty "),
    dqc(" 1st non-empty\n\n 2nd non-empty 	\n 	3rd non-empty ", " 1st non-empty\n2nd non-empty 3rd non-empty "),
    // 75
    dqc(" 1st non-empty\n\n 2nd non-empty	 \n	3rd non-empty ", " 1st non-empty\n2nd non-empty 3rd non-empty "),
    dqc("\n  ", " "),
    dqc("  \n  ", " "),
    dqc("\n\n  ", "\n"),
    dqc("\n\n\n  ", "\n\n"),
    // 80
    dqc("folded \nto a space,	\n \nto a line feed, or 	\\\n \\ 	non-content", "folded to a space,\nto a line feed, or \t \tnon-content"),
    dqc("folded \nto a space,\n \nto a line feed, or 	\\\n \\ 	non-content", "folded to a space,\nto a line feed, or \t \tnon-content"),
    //dqc("	\n\ndetected\n\n", "\t\ndetected\n"), // this case cannot be prefixed with anything.
    dqc(R"(This is a key\nthat has multiple lines\n)", "This is a key\nthat has multiple lines\n"),
    dqc("This is a key\n\nthat has multiple lines\n\n", "This is a key\nthat has multiple lines\n"),
    dqc(R"( ---)",  " ---"),
    // 85
    dqc(R"( ...)",  " ..."),
    dqc(R"( --- )",  " --- "),
    dqc(R"( ... )",  " ... "),
    dqc(R"(  ---  )",  "  ---  "),
    dqc(R"(  ...  )",  "  ...  "),
    // 90
    dqc(" ---\n",  " --- "),
    dqc(" ...\n",  " ... "),
    dqc("\\_\\_\\_\r\r\r\r\r\0\r", dqesc_underscore3),
    dqc("\\N\\N\\N\r\r\r\r\r\0\r", dqesc_N3),
    dqc("\\L\\L\\L\r\r\r\r\r\0\r", dqesc_L3),
    // 95
    dqc("\\P\\P\\P\r\r\r\r\r\0\r", dqesc_P3),
    dqc("\r\r\r\\_\0\\_\0\\_\r\r\r\r\r\0", dqesc_underscore3),
    dqc("\r\r\r\\N\0\\N\0\\N\r\r\r\r\r\0", dqesc_N3),
    dqc("\r\r\r\\L\0\\L\0\\L\r\r\r\r\r\0", dqesc_L3),
    dqc("\r\r\r\\P\0\\P\0\\P\r\r\r\r\r\0", dqesc_P3),
    // 100
    dqc("\r\r\r\\_\r\\_\r\\_\r\r\r\r\r\0", dqesc_underscore3),
    dqc("\r\r\r\\N\r\\N\r\\N\r\r\r\r\r\0", dqesc_N3),
    dqc("\r\r\r\\L\r\\L\r\\L\r\r\r\r\r\0", dqesc_L3),
    dqc("\r\r\r\\P\r\\P\r\\P\r\r\r\r\r\0", dqesc_P3),
    #undef dqc
};
C4_SUPPRESS_WARNING_MSVC_POP


//-----------------------------------------------------------------------------

TEST(double_quoted_filter, leading_tab)
{
}


//-----------------------------------------------------------------------------

struct DQuotedFilterSrcDstTest : public ::testing::TestWithParam<dquoted_case>
{
};


TEST_P(DQuotedFilterSrcDstTest, dst_is_same_size)
{
    dquoted_case dqc = GetParam();
    test_filter_src_dst(dqc.input, dqc.output, /*dst_sz*/dqc.output.len);
}

TEST_P(DQuotedFilterSrcDstTest, dst_is_larger_size)
{
    dquoted_case dqc = GetParam();
    test_filter_src_dst(dqc.input, dqc.output, /*sz*/dqc.output.len + 2u);
    test_filter_src_dst(dqc.input, dqc.output, /*sz*/dqc.output.len + 100u);
}

TEST_P(DQuotedFilterSrcDstTest, dst_is_smaller_size)
{
    dquoted_case dqc = GetParam();
    test_filter_src_dst(dqc.input, dqc.output, /*sz*/dqc.output.len / 2u);
}

TEST_P(DQuotedFilterSrcDstTest, dst_is_zero_size)
{
    dquoted_case dqc = GetParam();
    test_filter_src_dst(dqc.input, dqc.output, /*sz*/0u);
}



struct DQuotedFilterInplaceTest : public ::testing::TestWithParam<dquoted_case>
{
};


TEST_P(DQuotedFilterInplaceTest, dst_is_same_size)
{
    dquoted_case dqc = GetParam();
    test_filter_inplace(dqc.input, dqc.output, /*leading*/"", /*leading_expected*/"");
}

TEST_P(DQuotedFilterInplaceTest, dst_is_smaller_size)
{
    // test also with an expanding leading string ("\\L" expands from
    // two to three bytes). This ensures coverage of cases where
    // expected.len > capacity.
    dquoted_case dqc = GetParam();
    test_filter_inplace(dqc.input, dqc.output, /*leading*/"\\L\\L\\L\\L", /*leading_expected*/dqesc_L4);
}


INSTANTIATE_TEST_SUITE_P(double_quoted_filter,
                         DQuotedFilterSrcDstTest,
                         testing::ValuesIn(test_cases_filter));

INSTANTIATE_TEST_SUITE_P(double_quoted_filter,
                         DQuotedFilterInplaceTest,
                         testing::ValuesIn(test_cases_filter));


//-----------------------------------------------------------------------------

TEST(double_quoted, issue486)
{
    csubstr srcs[] = {
        "foo: \"test,\n bar\"" // ... this is valid
    };
    auto check = [](Tree const &t){
        ASSERT_TRUE(t.rootref().is_map());
        ASSERT_TRUE(t.rootref().has_child("foo"));
        ASSERT_TRUE(t["foo"].has_val());
        ASSERT_TRUE(t["foo"].is_val_dquo());
        ASSERT_EQ(t["foo"].val(), "test, bar");
    };
    for(csubstr src : srcs)
    {
        check(parse_in_arena(src));
        test_check_emit_check(src, check);
    }
}

TEST(double_quoted, leading_whitespace)
{
    csubstr val = "\n \tfoo";
    std::string emitted;
    {
        Tree t = parse_in_arena("\"\"");
        ASSERT_TRUE(t.rootref().is_val());
        ASSERT_TRUE(t.rootref().type().is_val_dquo());
        t.rootref().set_val(val);
        emitrs_yaml<std::string>(t, &emitted);
        _c4dbgpf("emitted: ~~~{}~~~", to_csubstr(emitted));
    }
    test_check_emit_check(to_csubstr(emitted), [&](Tree const &t){
        EXPECT_EQ(t.rootref().val(), val);
    });
}

TEST(double_quoted, escaped_chars)
{
    csubstr yaml = R"("\\\"\n\r\t\	\/\ \0\b\f\a\v\e\_\N\L\P")";
    Tree t = parse_in_arena(yaml);
    csubstr v = t.rootref().val();
    std::string actual = {v.str, v.len};
    // build the string like this because some of the characters are
    // filtered out under the double quotes
    EXPECT_EQ(actual, std::string(dqescparsed.str, dqescparsed.len));
}

TEST(double_quoted, test_suite_3RLN)
{
    csubstr yaml = R"(---
"1 leading
   \ttab"
---
"2 leading
    \	tab"
---
"3 leading
    	tab"
---
"4 leading
    \t  tab"
---
"5 leading
    \	  tab"
---
"6 leading
    	  tab"
)";
    test_check_emit_check(yaml, [](Tree const &t){
        EXPECT_EQ(t.docref(0).val(), "1 leading \ttab");
        EXPECT_EQ(t.docref(1).val(), "2 leading \ttab");
        EXPECT_EQ(t.docref(2).val(), "3 leading tab");
        EXPECT_EQ(t.docref(3).val(), "4 leading \t  tab");
        EXPECT_EQ(t.docref(4).val(), "5 leading \t  tab");
        EXPECT_EQ(t.docref(5).val(), "6 leading tab");
    });
}

TEST(double_quoted, test_suite_5GBF)
{
    csubstr yaml = R"(
Folding:
  "Empty line

  as a line feed"
Folding2:
  "Empty line

  as a line feed"
Folding3:
  "Empty line

  as a line feed"
)";
    test_check_emit_check(yaml, [](Tree const &t){
        ASSERT_TRUE(t.rootref().is_map());
        EXPECT_EQ(t["Folding"].val(), csubstr("Empty line\nas a line feed"));
        EXPECT_EQ(t["Folding2"].val(), csubstr("Empty line\nas a line feed"));
        EXPECT_EQ(t["Folding3"].val(), csubstr("Empty line\nas a line feed"));
    });
}

TEST(double_quoted, test_suite_6SLA)
{
    csubstr yaml = R"(
"foo\nbar:baz\tx \\$%^&*()x": 23
'x\ny:z\tx $%^&*()x': 24
)";
    test_check_emit_check(yaml, [](Tree const &t){
        ASSERT_TRUE(t.rootref().is_map());
        ASSERT_TRUE(t.rootref().has_child("foo\nbar:baz\tx \\$%^&*()x"));
        ASSERT_TRUE(t.rootref().has_child("x\\ny:z\\tx $%^&*()x"));
        ASSERT_EQ(t["foo\nbar:baz\tx \\$%^&*()x"].val(), csubstr("23"));
        ASSERT_EQ(t["x\\ny:z\\tx $%^&*()x"].val(), csubstr("24"));
    });
}

TEST(double_quoted, test_suite_6WPF)
{
    csubstr yaml = R"(
"
  foo 
 
    bar

  baz
"
)";
    test_check_emit_check(yaml, [](Tree const &t){
        ASSERT_TRUE(t.rootref().is_val());
        EXPECT_EQ(t.rootref().val(), csubstr(" foo\nbar\nbaz "));
    });
}

TEST(double_quoted, test_suite_9TFX)
{
    csubstr yaml = R"(
" 1st non-empty

 2nd non-empty 
 3rd non-empty "
)";
    test_check_emit_check(yaml, [](Tree const &t){
        ASSERT_TRUE(t.rootref().is_val());
        EXPECT_EQ(t.rootref().val(), csubstr(" 1st non-empty\n2nd non-empty 3rd non-empty "));
    });
}

TEST(double_quoted, test_suite_G4RS)
{
    csubstr yaml = R"(---
unicode: "\u263A\u2705\U0001D11E"
control: "\b1998\t1999\t2000\n"
hex esc: "\x0d\x0a is \r\n"
---
- "\x0d\x0a is \r\n"
---
{hex esc: "\x0d\x0a is \r\n"}
---
["\x0d\x0a is \r\n"]
)";
    test_check_emit_check(yaml, [](Tree const &t){
        EXPECT_EQ(t.docref(0)["unicode"].val(), csubstr(R"(☺✅𝄞)"));
        EXPECT_EQ(t.docref(0)["control"].val(), csubstr("\b1998\t1999\t2000\n"));
        EXPECT_EQ(t.docref(0)["hex esc"].val(), csubstr("\r\n is \r\n"));
        EXPECT_EQ(t.docref(1)[0].val(), csubstr("\r\n is \r\n"));
        EXPECT_EQ(t.docref(2)[0].val(), csubstr("\r\n is \r\n"));
        EXPECT_EQ(t.docref(3)[0].val(), csubstr("\r\n is \r\n"));
    });
}

TEST(double_quoted, test_suite_H2RW_0)
{
    std::string yaml = R"("a\n  \nb\n\nc\n\nd\n")";
    std::string emitted = R"("a\n  \nb\n\nc\n\nd\n"
)";
    test_check_emit_check(to_csubstr(yaml), [&](Tree const &t){
        ASSERT_EQ(t.rootref().val(), csubstr("a\n  \nb\n\nc\n\nd\n"));
        ASSERT_EQ(emitrs_yaml<std::string>(t), emitted);
    });
    test_check_emit_check(to_csubstr(emitted), [&](Tree const &t){
        ASSERT_EQ(t.rootref().val(), csubstr("a\n  \nb\n\nc\n\nd\n"));
        ASSERT_EQ(emitrs_yaml<std::string>(t), emitted);
    });
}

TEST(double_quoted, test_suite_KSS4)
{
    csubstr yaml = R"(
---
"quoted
string"
--- "quoted
string"
---
- "quoted
  string"
---
- "quoted
 string"
---
"quoted string": "quoted
  string"
)";
    test_check_emit_check(yaml, [](Tree const &t){
        EXPECT_EQ(t.docref(0).val(), "quoted string");
        EXPECT_EQ(t.docref(1).val(), "quoted string");
        EXPECT_EQ(t.docref(2)[0].val(), "quoted string");
        EXPECT_EQ(t.docref(3)[0].val(), "quoted string");
        EXPECT_EQ(t.docref(4)["quoted string"].val(), "quoted string");
    });
}

TEST(double_quoted, test_suite_NAT4)
{
    csubstr yaml = R"(
a: '
  '
b: '  
  '
c: "
  "
d: "  
  "
e: '

  '
f: "

  "
g: '


  '
h: "


  "
)";
    test_check_emit_check(yaml, [](Tree const &t){
        EXPECT_EQ(t["a"].val(), csubstr(" "));
        EXPECT_EQ(t["b"].val(), csubstr(" "));
        EXPECT_EQ(t["c"].val(), csubstr(" "));
        EXPECT_EQ(t["d"].val(), csubstr(" "));
        EXPECT_EQ(t["e"].val(), csubstr("\n"));
        EXPECT_EQ(t["f"].val(), csubstr("\n"));
        EXPECT_EQ(t["g"].val(), csubstr("\n\n"));
        EXPECT_EQ(t["h"].val(), csubstr("\n\n"));
    });
}

TEST(double_quoted, test_suite_NP9H)
{
    csubstr yaml = R"(
"folded 
to a space,	
 
to a line feed, or 	\
 \ 	non-content"
)";
    test_check_emit_check(yaml, [](Tree const &t){
        ASSERT_TRUE(t.rootref().is_val());
        EXPECT_EQ(t.rootref().val(), csubstr("folded to a space,\nto a line feed, or \t \tnon-content"));
    });
}

TEST(double_quoted, test_suite_Q8AD)
{
    csubstr yaml = R"(
"folded 
to a space,
 
to a line feed, or 	\
 \ 	non-content"
)";
    test_check_emit_check(yaml, [](Tree const &t){
        ASSERT_TRUE(t.rootref().is_val());
        EXPECT_EQ(t.rootref().val(), csubstr("folded to a space,\nto a line feed, or \t \tnon-content"));
    });
}

TEST(double_quoted, test_suite_R4YG)
{
    csubstr yaml = R"(
- "	

 detected

 "
)";
    test_check_emit_check(yaml, [](Tree const &t){
        EXPECT_EQ(t[0].val(), csubstr("\t\ndetected\n"));
    });
}

TEST(double_quoted, test_suite_L24T)
{
    csubstr yaml = R"(foo: "x\n \n")";
    std::string expected = "foo: \"x\\n \\n\"\n";
    test_check_emit_check(yaml, [&](Tree const &t){
        EXPECT_EQ(t["foo"].val(), csubstr("x\n \n"));
        EXPECT_EQ(emitrs_yaml<std::string>(t), expected);
    });
}


//-----------------------------------------------------------------------------

static void verify_error_is_reported(csubstr case_name, csubstr yaml, Location loc={})
{
    SCOPED_TRACE(case_name);
    SCOPED_TRACE(yaml);
    Tree tree;
    ExpectError::check_error_parse(&tree, [&](){
        parse_in_arena(yaml, &tree);
    }, loc);
}

TEST(double_quoted, fuzz_crash_0)
{
    verify_error_is_reported("short case",
                             "&1 !kt1 \"%':\n"
                             "\n"
                             " k\": c\n"
                             "",
                             Location(3, 6));
    verify_error_is_reported("full case",
                             "&1 !kt1 \"%':\n"
                             "\n"
                             "  '.':\n"
                             "\n"
                             "  ',':\n"
                             "\n"
                             "  '':\n"
                             "\n"
                             "  '':\n"
                             "\n"
                             "\n"
                             "k\": c\n"
                             "",
                             Location(12, 5));
}


//-----------------------------------------------------------------------------

TEST(double_quoted, error_on_unmatched_quotes)
{
    verify_error_is_reported("doc", R"(")");
    verify_error_is_reported("map block", R"(foo: "'
bar: "")");
    verify_error_is_reported("seq block", R"(- "'
- "")");
    verify_error_is_reported("map flow", R"({foo: "', bar: ""})");
    verify_error_is_reported("seq flow", R"(["', ""])");
}

TEST(double_quoted, error_on_unmatched_quotes_with_escapes)
{
    verify_error_is_reported("doc", R"("\")");
    verify_error_is_reported("map block", R"(foo: "\"'
bar: "")");
    verify_error_is_reported("seq block", R"(- "\"'
- "")");
    verify_error_is_reported("map flow", R"({foo: "\"', bar: ""})");
    verify_error_is_reported("seq flow", R"(["\"', ""])");
}

TEST(double_quoted, error_on_unmatched_quotes_at_end)
{
    verify_error_is_reported("map block", R"(foo: ""
bar: "')");
    verify_error_is_reported("seq block", R"(- ""
- "')");
    verify_error_is_reported("map flow", R"({foo: "", bar: "'})");
    verify_error_is_reported("seq flow", R"(["", "'])");
}

TEST(double_quoted, error_on_unmatched_quotes_at_end_with_escapes)
{
    verify_error_is_reported("map block", R"(foo: ""
bar: "\"')");
    verify_error_is_reported("seq block", R"(- ""
- "\"')");
    verify_error_is_reported("map flow", R"({foo: "", bar: "\"'})");
    verify_error_is_reported("seq flow", R"(["", "\"'])");
}

TEST(double_quoted, error_on_unclosed_quotes)
{
    verify_error_is_reported("map block", R"(foo: ",
bar: what)");
    verify_error_is_reported("seq block", R"(- "
- what)");
    verify_error_is_reported("map flow", R"({foo: ", bar: what})");
    verify_error_is_reported("seq flow", R"([", what])");
}

TEST(double_quoted, error_on_unclosed_quotes_with_escapes)
{
    verify_error_is_reported("map block", R"(foo: "\",
bar: what)");
    verify_error_is_reported("seq block", R"(- "\"
- what)");
    verify_error_is_reported("map flow", R"({foo: "\", bar: what})");
    verify_error_is_reported("seq flow", R"(["\", what])");
}

TEST(double_quoted, error_on_unclosed_quotes_at_end)
{
    verify_error_is_reported("map block", R"(foo: what
bar: ")");
    verify_error_is_reported("seq block", R"(- what
- ")");
    verify_error_is_reported("map flow", R"({foo: what, bar: "})");
    verify_error_is_reported("seq flow", R"([what, "])");
}

TEST(double_quoted, error_on_unclosed_quotes_at_end_with_escapes)
{
    verify_error_is_reported("map block", R"(foo: what
bar: "\")");
    verify_error_is_reported("seq block", R"(- what
- "\")");
    verify_error_is_reported("map flow", R"({foo: what, bar: "\"})");
    verify_error_is_reported("seq flow", R"([what, "\"])");
}

TEST(double_quoted, error_on_bad_utf_codepoints)
{
    verify_error_is_reported("incomplete \\x 0", R"(foo: "\x")");
    verify_error_is_reported("incomplete \\x 1", R"(foo: "\x1")");
    verify_error_is_reported("bad value  \\x"  , R"(foo: "\xko")");
    verify_error_is_reported("incomplete \\u 0", R"(foo: "\u")");
    verify_error_is_reported("incomplete \\u 1", R"(foo: "\u1")");
    verify_error_is_reported("incomplete \\u 2", R"(foo: "\u12")");
    verify_error_is_reported("incomplete \\u 3", R"(foo: "\u123")");
    verify_error_is_reported("bad value  \\u"  , R"(foo: "\ukoko")");
    verify_error_is_reported("incomplete \\U 0", R"(foo: "\U")");
    verify_error_is_reported("incomplete \\U 1", R"(foo: "\U1")");
    verify_error_is_reported("incomplete \\U 2", R"(foo: "\U12")");
    verify_error_is_reported("incomplete \\U 3", R"(foo: "\U123")");
    verify_error_is_reported("incomplete \\U 4", R"(foo: "\U1234")");
    verify_error_is_reported("incomplete \\U 5", R"(foo: "\U12345")");
    verify_error_is_reported("incomplete \\U 6", R"(foo: "\U123456")");
    verify_error_is_reported("incomplete \\U 7", R"(foo: "\U1234567")");
    verify_error_is_reported("bad value  \\U"  , R"(foo: "\Ukokokoko")");
}

TEST(double_quoted, github253)
{
    {
        Tree tree;
        NodeRef root = tree.rootref();
        root.set_map();
        root["t"].set_val("t't\\nt", VAL_DQUO);
        std::string s = emitrs_yaml<std::string>(tree);
        Tree tree2 = parse_in_arena(to_csubstr(s));
        EXPECT_EQ(tree2["t"].val(), tree["t"].val());
    }
    {
        Tree tree;
        NodeRef root = tree.rootref();
        root.set_map();
        root["t"].set_val("t't\\nt", VAL_SQUO);
        std::string s = emitrs_yaml<std::string>(tree);
        Tree tree2 = parse_in_arena(to_csubstr(s));
        EXPECT_EQ(tree2["t"].val(), tree["t"].val());
    }
    {
        Tree tree;
        NodeRef root = tree.rootref();
        root.set_map();
        root["s"].set_val("t\rt", VAL_DQUO);
        std::string s = emitrs_yaml<std::string>(tree);
        EXPECT_EQ(s, "s: \"t\\rt\"\n");
        Tree tree2 = parse_in_arena(to_csubstr(s));
        EXPECT_EQ(tree2["s"].val(), tree["s"].val());
    }
}

TEST(double_quoted, emit_control_and_nonprintable_chars)
{
    // Verify every C0 control character U+0000..U+001F in double-quoted YAML
    const char *c0_esc[32] = {
        "\\0",   "\\x01", "\\x02", "\\x03",
        "\\x04", "\\x05", "\\x06", "\\a",
        "\\b",   "\t",    "\\n",   "\\v",
        "\\f",   "\\r",   "\\x0E", "\\x0F",
        "\\x10", "\\x11", "\\x12", "\\x13",
        "\\x14", "\\x15", "\\x16", "\\x17",
        "\\x18", "\\x19", "\\x1A", "\\e",
        "\\x1C", "\\x1D", "\\x1E", "\\x1F",
    };
    for(unsigned cp = 0; cp < 32u; ++cp)
    {
        RYML_TRACE_FMT("cp={} ({})", cp, c0_esc[cp]);
        const char ch = static_cast<char>(cp);
        const std::string key_str = std::string("k") + ch + "z";
        const std::string val_str = std::string("a") + ch + "b";
        const std::string exp_key = std::string("\"k") + c0_esc[cp] + "z\"";
        const std::string exp_val = std::string("\"a") + c0_esc[cp] + "b\"";

        // Block map with explicit DQUO
        {
            Tree t;
            t.rootref().set_map(BLOCK);
            NodeRef c = t.rootref().append_child();
            c.set_key(to_csubstr(key_str), KEY_DQUO);
            c.set_val(to_csubstr(val_str), VAL_DQUO);
            const std::string expected = exp_key + ": " + exp_val + "\n";
            test_emit_yaml_same_ints_(t, expected);

            Tree rt = parse_in_arena(to_csubstr(expected));
            ASSERT_EQ(rt.rootref().num_children(), 1u);
            EXPECT_EQ(rt.rootref().first_child().key(), to_csubstr(key_str));
            EXPECT_EQ(rt.rootref().first_child().val(), to_csubstr(val_str));
        }
        // Flow map with auto-selected style (for non-TAB/LF control chars, including CR)
        if(cp != 0x09u && cp != 0x0au)
        {
            Tree t;
            t.rootref().set_map(FLOW_SL);
            NodeRef c = t.rootref().append_child();
            c.set_key(to_csubstr(key_str));
            c.set_val(to_csubstr(val_str));
            const std::string expected = "{" + exp_key + ": " + exp_val + "}";
            test_emit_yaml_same_ints_(t, expected);

            Tree rt = parse_in_arena(to_csubstr(expected));
            ASSERT_EQ(rt.rootref().num_children(), 1u);
            EXPECT_EQ(rt.rootref().first_child().key(), to_csubstr(key_str));
            EXPECT_EQ(rt.rootref().first_child().val(), to_csubstr(val_str));
        }
    }

    // DEL (U+007F) and all C1 control characters U+0080..U+009F (including NEL -> \N)
    {
        auto check_kv = [](std::string const& raw, std::string const& esc){
            RYML_TRACE_FMT("esc={}", esc);
            const std::string key_str = "k" + raw + "z";
            const std::string val_str = "a" + raw + "b";
            const std::string exp_block = "\"k" + esc + "z\": \"a" + esc + "b\"\n";
            const std::string exp_flow = "{\"k" + esc + "z\": \"a" + esc + "b\"}";

            Tree tb;
            tb.rootref().set_map(BLOCK);
            NodeRef cb = tb.rootref().append_child();
            cb.set_key(to_csubstr(key_str));
            cb.set_val(to_csubstr(val_str));
            test_emit_yaml_same_ints_(tb, exp_block);
            Tree rtb = parse_in_arena(to_csubstr(exp_block));
            EXPECT_EQ(rtb.rootref().first_child().key(), to_csubstr(key_str));
            EXPECT_EQ(rtb.rootref().first_child().val(), to_csubstr(val_str));

            Tree tf;
            tf.rootref().set_map(FLOW_SL);
            NodeRef cf = tf.rootref().append_child();
            cf.set_key(to_csubstr(key_str));
            cf.set_val(to_csubstr(val_str));
            test_emit_yaml_same_ints_(tf, exp_flow);
            Tree rtf = parse_in_arena(to_csubstr(exp_flow));
            EXPECT_EQ(rtf.rootref().first_child().key(), to_csubstr(key_str));
            EXPECT_EQ(rtf.rootref().first_child().val(), to_csubstr(val_str));
        };

        check_kv(std::string(1, '\x7f'), "\\x7F");

        static constexpr const char hex[] = "0123456789ABCDEF";
        for(unsigned cp = 0x80u; cp <= 0x9fu; ++cp)
        {
            std::string utf8;
            utf8.push_back(static_cast<char>(0xc2u));
            utf8.push_back(static_cast<char>(cp));
            std::string esc = (cp == 0x85u)
                ? std::string("\\N")
                : (std::string("\\x") + hex[cp >> 4u] + hex[cp & 0x0fu]);
            check_kv(utf8, esc);
        }

        // YAML 1.1 line/paragraph separators, BOM, and BMP non-characters
        check_kv("\xe2\x80\xa8", "\\L");
        check_kv("\xe2\x80\xa9", "\\P");
        check_kv("\xef\xbb\xbf", "\\uFEFF");
        check_kv("\xef\xbf\xbe", "\\uFFFE");
        check_kv("\xef\xbf\xbf", "\\uFFFF");
    }

    // Consecutive multi-byte escapes and boundary positions (start/end of scalar)
    {
        const char raw_arr[] = "\x00\x7f\xc2\x80\xc2\x85\xe2\x80\xa8\xe2\x80\xa9\xef\xbb\xbf\xef\xbf\xbe\xef\xbf\xbf";
        const csubstr raw(raw_arr, sizeof(raw_arr) - 1);
        const std::string expected = "\"\\0\\x7F\\x80\\N\\L\\P\\uFEFF\\uFFFE\\uFFFF\"\n";
        Tree t;
        t.rootref().set_val(raw);
        test_emit_yaml_same_ints_(t, expected);
        Tree rt = parse_in_arena(to_csubstr(expected));
        EXPECT_EQ(rt.rootref().val(), raw);
    }

    // Root scalar starting with BOM (U+FEFF): unescaped BOM at stream start would be stripped on reparse
    {
        const std::string raw = "\xef\xbb\xbf""hello";
        const std::string expected = "\"\\uFEFFhello\"\n";
        Tree t;
        t.rootref().set_val(to_csubstr(raw));
        test_emit_yaml_same_ints_(t, expected);
        Tree rt = parse_in_arena(to_csubstr(expected));
        EXPECT_EQ(rt.rootref().val(), to_csubstr(raw));
    }

    // Single-character control scalars, NEL/LS/PS followed by space, and 16/32-byte chunk-boundary straddling
    {
        struct BoundaryCase { csubstr raw; const char *expected; };
        const char nul1[] = "\x00";
        const BoundaryCase cases[] = {
            {csubstr(nul1, 1),                      "\"\\0\"\n"},
            {csubstr("\x01"),                       "\"\\x01\"\n"},
            {csubstr("\r"),                         "\"\\r\"\n"},
            {csubstr("\x7f"),                       "\"\\x7F\"\n"},
            {csubstr("a\xc2\x85 b"),                "\"a\\N b\"\n"},
            {csubstr("a\xe2\x80\xa8 b"),            "\"a\\L b\"\n"},
            {csubstr("a\xe2\x80\xa9 b"),            "\"a\\P b\"\n"},
            // straddles 16-byte (dquo) chunk boundary at offset 15..17
            {csubstr("0123456789abcde\xe2\x80\xa8""z"),
                                                    "\"0123456789abcde\\Lz\"\n"},
            // straddles 32-byte (scalar_style_query_squo) chunk boundary at offset 31..33
            {csubstr("0123456789abcdef0123456789abcde\xe2\x80\xa8""z"),
                                                    "\"0123456789abcdef0123456789abcde\\Lz\"\n"},
            {csubstr("0123456789abcdef0123456789abcde\xc2\x85""z"),
                                                    "\"0123456789abcdef0123456789abcde\\Nz\"\n"},
            // control byte immediately after a full 32-byte clean chunk
            {csubstr("0123456789abcdef0123456789abcdef\x01""z"),
                                                    "\"0123456789abcdef0123456789abcdef\\x01z\"\n"},
            // >32 bytes of multi-byte UTF-8 followed by a control byte in the tail
            {csubstr("\xe4\xb8\xad\xe6\x96\x87\xe6\xb5\x8b\xe8\xaf\x95"
                     "\xe4\xb8\xad\xe6\x96\x87\xe6\xb5\x8b\xe8\xaf\x95"
                     "\xe4\xb8\xad\xe6\x96\x87\xe6\xb5\x8b\xe8\xaf\x95\x01""end"),
                                                    "\"\xe4\xb8\xad\xe6\x96\x87\xe6\xb5\x8b\xe8\xaf\x95"
                                                    "\xe4\xb8\xad\xe6\x96\x87\xe6\xb5\x8b\xe8\xaf\x95"
                                                    "\xe4\xb8\xad\xe6\x96\x87\xe6\xb5\x8b\xe8\xaf\x95\\x01end\"\n"},
        };
        for(BoundaryCase const& bc : cases)
        {
            RYML_TRACE_FMT("expected={}", bc.expected);
            Tree t;
            t.rootref().set_val(bc.raw);
            test_emit_yaml_same_ints_(t, bc.expected);
            Tree rt = parse_in_arena(to_csubstr(bc.expected));
            EXPECT_EQ(rt.rootref().val(), bc.raw);
        }
    }

    // Invalid UTF-8 lead bytes immediately followed by a control byte:
    // the invalid lead byte passes through raw while the following control byte is escaped
    {
        struct InvalidLeadCtrlCase { const char *raw; const char *expected; };
        const InvalidLeadCtrlCase cases[] = {
            {"a\xc2\x01""b",     "\"a\xc2\\x01b\"\n"},
            {"a\xc2\x7f""b",     "\"a\xc2\\x7Fb\"\n"},
            {"a\xe2\x80\x01""b", "\"a\xe2\x80\\x01b\"\n"},
            {"a\xef\xbb\x01""b", "\"a\xef\xbb\\x01b\"\n"},
        };
        for(InvalidLeadCtrlCase const& ic : cases)
        {
            RYML_TRACE_FMT("expected={}", ic.expected);
            Tree t;
            t.rootref().set_val(to_csubstr(ic.raw));
            test_emit_yaml_same_ints_(t, ic.expected);
            Tree rt = parse_in_arena(to_csubstr(ic.expected));
            EXPECT_EQ(rt.rootref().val(), to_csubstr(ic.raw));
        }
    }

    // Printable UTF-8 sequences sharing lead bytes (0xC2, 0xE2, 0xEF) and truncated/invalid UTF-8 pass through unchanged
    {
        const std::string passthrough_cases[] = {
            "a\xc2\xa0""b",          // U+00A0 NBSP
            "a\xc2\xa9""b",          // U+00A9 copyright
            "a\xe2\x80\x94""b",      // U+2014 em-dash (0xE2 0x80 ...)
            "a\xe2\x9c\x85""b",      // U+2705 check mark (0xE2 ...)
            "a\xef\xbb\xbe""b",      // U+FEFE (0xEF 0xBB ...)
            "a\xef\xbf\xbd""b",      // U+FFFD replacement char (0xEF 0xBF ...)
            "a\xef\xa4\x80""b",      // U+F900 (0xEF ...)
            "0123456789abcdef0123456789abcde\xe2\x80\x94""0123456789abcdef0123456789abcdef", // UTF-8 straddling 32-byte chunk boundary
            "a\xc2",                 // truncated 0xC2 at end
            "a\xc2""b",              // invalid 0xC2 followed by ASCII
            "a\xe2\x80",             // truncated 0xE2 0x80 at end
            "a\xef\xbf",             // truncated 0xEF 0xBF at end
        };
        for(std::string const& s : passthrough_cases)
        {
            RYML_TRACE_FMT("passthrough={}", escaped_scalar(to_csubstr(s)));
            Tree t;
            t.rootref().set_map(FLOW_SL);
            t.rootref()["k"].set_val(to_csubstr(s), VAL_DQUO);
            const std::string expected = "{k: \"" + s + "\"}";
            test_emit_yaml_same_ints_(t, expected);
            EXPECT_TRUE(scalar_style_query_squo(to_csubstr(s)));
        }
    }
}

} // namespace yml
} // namespace c4

C4_SUPPRESS_WARNING_GCC_CLANG_POP
