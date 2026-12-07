#ifndef C4_YML_SCALAR_STYLE_HPP_
#include "c4/yml/scalar_style.hpp"
#endif
#ifndef C4_YML_SCALAR_CHARCONV_HPP_
#include "c4/yml/scalar_charconv.hpp"
#endif
#ifndef C4_YML_ERROR_HPP_
#include "c4/yml/error.hpp"
#endif


namespace c4 {
namespace yml {

namespace {

// Whether any of the 32 bytes at p may need a closer look in
// scalar_style_query_squo(): C0 controls (including '\n'), DEL, and
// the UTF-8 lead bytes (0xC2, 0xE2, 0xEF) of the code points that
// need escaping. Accumulates without branching so that compilers can
// vectorize the loop.
C4_ALWAYS_INLINE bool squo_chunk_needs_check_(const char *p) noexcept
{
    uint8_t hit = 0;
    for(size_t k = 0; k < 32u; ++k)
    {
        const uint8_t b = static_cast<uint8_t>(p[k]);
        const uint8_t c0 = static_cast<uint8_t>(b < UINT8_C(0x20));
        const uint8_t del = static_cast<uint8_t>(b == UINT8_C(0x7f));
        const uint8_t c2e2 = static_cast<uint8_t>((static_cast<unsigned>(b) | 0x20u) == 0xe2u);
        const uint8_t ef = static_cast<uint8_t>(b == UINT8_C(0xef));
        hit = static_cast<uint8_t>(hit + c0 + del + c2e2 + ef);
    }
    return hit != 0;
}

// Whether the character starting at s[i] (whose first byte is c) can
// only be written as an escape sequence, ie in a double-quoted
// scalar. This includes CR: outside double quotes it is a line break,
// which parsers normalize away. Keep in sync with
// detail::emit_scalar_dquo_().
bool needs_escape_(csubstr s, size_t i, uint8_t c) noexcept
{
    if(c < UINT8_C(0x20))
        return c != '\t' && c != '\n';
    if(c == UINT8_C(0x7f))
        return true;
    if(c == UINT8_C(0xc2)) // U+0080..U+009F
        return i + 1 < s.len
            && static_cast<uint8_t>(s.str[i + 1]) >= UINT8_C(0x80)
            && static_cast<uint8_t>(s.str[i + 1]) <= UINT8_C(0x9f);
    if(c == UINT8_C(0xe2)) // U+2028, U+2029
        return i + 2 < s.len
            && static_cast<uint8_t>(s.str[i + 1]) == UINT8_C(0x80)
            && (static_cast<uint8_t>(s.str[i + 2]) == UINT8_C(0xa8)
                || static_cast<uint8_t>(s.str[i + 2]) == UINT8_C(0xa9));
    if(c == UINT8_C(0xef) && i + 2 < s.len) // U+FEFF, U+FFFE, U+FFFF
    {
        const uint8_t mid = static_cast<uint8_t>(s.str[i + 1]);
        const uint8_t last = static_cast<uint8_t>(s.str[i + 2]);
        return (mid == UINT8_C(0xbb) && last == UINT8_C(0xbf))
            || (mid == UINT8_C(0xbf) && (last == UINT8_C(0xbe) || last == UINT8_C(0xbf)));
    }
    return false;
}

} // namespace


bool scalar_style_query_squo(csubstr scalar) noexcept
{
    // see https://www.yaml.info/learn/quote.html#noplain
    // cannot have whitespace around a newline, as it would be
    // folded away when parsing; nor characters that can only be
    // written as escape sequences
    size_t i = 0;
    while(i < scalar.len)
    {
        while(i + 32u <= scalar.len && !squo_chunk_needs_check_(scalar.str + i))
            i += 32u;
        const size_t end = (i + 32u <= scalar.len) ? (i + 32u) : scalar.len;
        for(; i < end; ++i)
        {
            const uint8_t curr = static_cast<uint8_t>(scalar.str[i]);
            if C4_LIKELY(curr >= UINT8_C(0x20) && curr < UINT8_C(0x7f))
                continue;
            if(curr == '\n')
            {
                if(i > 0 && (scalar.str[i - 1] == ' ' || scalar.str[i - 1] == '\t'))
                    return false;
                if(i + 1 < scalar.len && (scalar.str[i + 1] == ' ' || scalar.str[i + 1] == '\t'))
                    return false;
            }
            else if(needs_escape_(scalar, i, curr))
            {
                return false;
            }
        }
    }
    return true;
}


namespace {
bool is_wsnl_(char c) noexcept
{
    return c == ' ' || c == '\n' || c == '\t' || c == '\r';
}
bool is_valid_bulk_(csubstr s, size_t i)
{
    C4_ASSERT(i >= 1 && i+1 < s.len);
    C4_ASSERT(s.str[i] == ':' || s.str[i] == '#');
    switch(s.str[i])
    {
    case ':': return !is_wsnl_(s.str[i+1]);
    case '#': return !is_wsnl_(s.str[i-1]);
    }
    C4_UNREACHABLE(); // LCOV_EXCL_LINE
}
} // namespace


bool scalar_style_query_plain_flow(csubstr scalar) noexcept
{
    // see https://www.yaml.info/learn/quote.html#noplain
    if(!scalar.len)
        return !scalar.str;
    // same whitespace constraints as single-quoted scalars
    if(!scalar_style_query_squo(scalar))
        return false;
    // first
    switch(scalar.str[0])
    {
    case ' ': case '\n': case '\t': case '\r':
    case '!': case '&': case '*': case ',':
    case '"': case '\'': case '|': case '>':
    case '{': case '}': case '[': case ']':
    case '#': case '`': case '%': case '@':
        return false;
    case '-': case ':': case '?':
        if(scalar.len == 1 || (scalar.str[1] == ' ' || scalar.str[1] == '\t'))
            return false;
        break;
    }
    // bulk
    for(size_t i = 1; i + 1 < scalar.len; ++i)
    {
        switch(scalar.str[i])
        {
        case ',': case '{': case '}': case '[': case ']':
            return false;
        case ':': case '#':
            if(!is_valid_bulk_(scalar, i))
                return false;
            break;
        }
    }
    // last
    if(scalar.len > 1)
    {
        switch(scalar.back())
        {
        case ' ': case '\n': case '\t': case '\r':
        case ',':
        case '{': case '}':
        case '[': case ']':
        case '#':
        case ':':
            return false;
        }
    }
    return true;
}


bool scalar_style_query_plain_block(csubstr scalar) noexcept
{
    // see https://www.yaml.info/learn/quote.html#noplain
    if(!scalar.len)
        return !scalar.str;
    // same whitespace constraints as single-quoted scalars
    if(!scalar_style_query_squo(scalar))
        return false;
    // first
    switch(scalar.str[0])
    {
    case ' ': case '\n': case '\t': case '\r':
    case '!': case '&': case '*': case ',':
    case '"': case '\'': case '|': case '>':
    case '{': case '}': case '[': case ']':
    case '#': case '`': case '%': case '@':
        return false;
    case '-': case ':': case '?':
        if (scalar.len == 1 || (scalar.str[1] == ' ' || scalar.str[1] == '\t'))
            return false;
        break;
    }
    // bulk
    for(size_t i = 1; i + 1 < scalar.len; ++i)
    {
        switch(scalar.str[i])
        {
        case ':': case '#':
            if(!is_valid_bulk_(scalar, i))
                return false;
            break;
        }
    }
    // last
    if(scalar.len > 1)
    {
        switch(scalar.back())
        {
        case ' ': case '\n': case '\t': case '\r':
        case '#':
        case ':':
            return false;
        }
    }
    return true;
}


// see also ievt implementation in emitter_ints
NodeType scalar_style_choose_block(csubstr scalar) noexcept
{
    if(scalar.len)
    {
        if(scalar_style_query_plain_block(scalar))
            return SCALAR_PLAIN;
        else if(scalar_style_query_squo(scalar))
            return SCALAR_SQUO;
        return SCALAR_DQUO;
    }
    return scalar.str ? SCALAR_SQUO : SCALAR_PLAIN;
}


// see also ievt implementation in emitter_ints
NodeType scalar_style_choose_json(csubstr scalar) noexcept
{
    // do not quote numbers or special scalars
    return scalar_is_plain_number_json(scalar)
        || scalar_is_special_json(scalar) ? SCALAR_PLAIN : SCALAR_DQUO;
}

} // namespace yml
} // namespace c4
