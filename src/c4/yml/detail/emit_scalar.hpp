#ifndef C4_YML_DETAIL_EMIT_SCALAR_HPP_
#define C4_YML_DETAIL_EMIT_SCALAR_HPP_

#ifndef C4_YML_ERROR_HPP_
#include "c4/yml/error.hpp"
#endif
#ifndef C4_YML_SCALAR_CHARCONV_HPP_
#include "c4/yml/scalar_charconv.hpp"
#endif

namespace c4 {
namespace yml {
namespace detail {


template<class Emitter>
C4_NODISCARD size_t emit_escaped_newlines_(Emitter *em, csubstr s, size_t i)
{
    RYML_ASSERT_BASIC_(s.len > i);
    RYML_ASSERT_BASIC_(s.str[i] == '\n');
    //_c4dbgpf("nl@i={} rem=[{}]~~~{}~~~", i, s.sub(i).len, s.sub(i));
    // add an extra newline for each sequence of consecutive
    // newline/whitespace
    em->newl_();
    do
    {
        em->newl_(); // write the newline again
        ++i; // increase the outer loop counter!
    } while(i < s.len && s.str[i] == '\n');
    RYML_ASSERT_BASIC_(i > 0);
    --i;
    RYML_ASSERT_BASIC_(s.str[i] == '\n');
    return i;
}


template<class Emitter>
void emit_scalar_plain_(Emitter *em, csubstr s, typename Emitter::indent_type ilevel)
{
    if C4_UNLIKELY(ilevel == 0 && (s.begins_with("...") || s.begins_with("---")))
    {
        em->indent_(ilevel + 1); // indent the next line
        ++ilevel;
    }
    size_t pos = 0; // tracks the last character that was already written
    for(size_t i = 0; i < s.len; ++i)
    {
        const char curr = s.str[i];
        if(curr == '\n')
        {
            csubstr sub = s.range(pos, i);
            em->write_(sub);  // write everything up to (including) this newline
            i = detail::emit_escaped_newlines_(em, s, i);
            pos = i+1;
            if(pos < s.len)
                em->indent_(ilevel + 1); // indent the next line
        }
    }
    // write remaining characters at the end of the string
    if(pos < s.len)
        em->write_(s.sub(pos));
}


// Whether any of the 16 bytes at p may need escaping in a
// double-quoted scalar: C0 controls, '"', '\\', DEL, and the UTF-8
// lead bytes (0xC2, 0xE2, 0xEF) of the other code points escaped by
// emit_scalar_dquo_(). Accumulates without branching so that
// compilers can vectorize the loop.
C4_ALWAYS_INLINE bool dquo_chunk_needs_check_(const char *p) noexcept
{
    uint8_t hit = 0;
    for(size_t k = 0; k < 16u; ++k)
    {
        const uint8_t b = static_cast<uint8_t>(p[k]);
        const uint8_t c0 = static_cast<uint8_t>(b < UINT8_C(0x20));
        const uint8_t quo = static_cast<uint8_t>(b == UINT8_C('"'));
        const uint8_t bsl = static_cast<uint8_t>(b == UINT8_C('\\'));
        const uint8_t del = static_cast<uint8_t>(b == UINT8_C(0x7f));
        const uint8_t c2e2 = static_cast<uint8_t>((static_cast<unsigned>(b) | 0x20u) == 0xe2u);
        const uint8_t ef = static_cast<uint8_t>(b == UINT8_C(0xef));
        hit = static_cast<uint8_t>(hit + c0 + quo + bsl + del + c2e2 + ef);
    }
    return hit != 0;
}

template<class Emitter>
void emit_scalar_dquo_(Emitter *em, csubstr s)
{
    static constexpr const char hexdigits[] = "0123456789ABCDEF";
    char hexesc[4] = {'\\', 'x', '0', '0'};
    size_t pos = 0; // tracks the last character that was already written
    size_t i = 0;
    em->write_('"');
    while(i < s.len)
    {
        while(i + 16u <= s.len && !dquo_chunk_needs_check_(s.str + i))
            i += 16u;
        const size_t end = (i + 16u <= s.len) ? (i + 16u) : s.len;
        for(; i < end; ++i)
        {
            const uint8_t curr = static_cast<uint8_t>(s.str[i]);
            if C4_LIKELY(curr >= UINT8_C(0x20) && curr < UINT8_C(0x7f) && curr != '"' && curr != '\\')
                continue;
            // YAML 1.2.2 section 5.1 requires characters outside
            // c-printable to be escaped on output. NEL, LS and PS are
            // line breaks for YAML 1.1 parsers; the BOM should be
            // escaped as per section 5.2.
            csubstr esc = {};
            size_t width = 1; // number of bytes replaced by esc
            switch(curr)
            {
            case '"': esc = "\\\""; break;
            case '\\': esc = "\\\\"; break;
            case '\n': esc = "\\n"; break;
            case '\r': esc = "\\r"; break;
            case '\t': break;
            case '\0': esc = "\\0"; break;
            case '\a': esc = "\\a"; break;
            case '\b': esc = "\\b"; break;
            case '\v': esc = "\\v"; break;
            case '\f': esc = "\\f"; break;
            case UINT8_C(0x1b): esc = "\\e"; break;
            case UINT8_C(0xc2): // U+0080..U+009F
                if(i + 1 < s.len)
                {
                    const uint8_t next = static_cast<uint8_t>(s.str[i + 1]);
                    if(next == UINT8_C(0x85))
                    {
                        esc = "\\N";
                        width = 2;
                    }
                    else if(next >= UINT8_C(0x80) && next <= UINT8_C(0x9f))
                    {
                        hexesc[2] = hexdigits[next >> 4u];
                        hexesc[3] = hexdigits[next & 0xfu];
                        esc = csubstr(hexesc, sizeof(hexesc));
                        width = 2;
                    }
                }
                break;
            case UINT8_C(0xe2): // U+2028, U+2029
                if(i + 2 < s.len && static_cast<uint8_t>(s.str[i + 1]) == UINT8_C(0x80))
                {
                    const uint8_t last = static_cast<uint8_t>(s.str[i + 2]);
                    if(last == UINT8_C(0xa8) || last == UINT8_C(0xa9))
                    {
                        esc = (last == UINT8_C(0xa8)) ? csubstr("\\L") : csubstr("\\P");
                        width = 3;
                    }
                }
                break;
            case UINT8_C(0xef): // U+FEFF, U+FFFE, U+FFFF
                if(i + 2 < s.len)
                {
                    const uint8_t mid = static_cast<uint8_t>(s.str[i + 1]);
                    const uint8_t last = static_cast<uint8_t>(s.str[i + 2]);
                    if(mid == UINT8_C(0xbb) && last == UINT8_C(0xbf))
                        esc = "\\uFEFF";
                    else if(mid == UINT8_C(0xbf) && last == UINT8_C(0xbe))
                        esc = "\\uFFFE";
                    else if(mid == UINT8_C(0xbf) && last == UINT8_C(0xbf))
                        esc = "\\uFFFF";
                    if(esc.len)
                        width = 3;
                }
                break;
            default: // other C0 controls and DEL
                if(curr < UINT8_C(0x20) || curr == UINT8_C(0x7f))
                {
                    hexesc[2] = hexdigits[curr >> 4u];
                    hexesc[3] = hexdigits[curr & 0xfu];
                    esc = csubstr(hexesc, sizeof(hexesc));
                }
                break;
            }
            if(esc.len)
            {
                em->write_(s.range(pos, i)); // write everything up to (excluding) this char
                em->write_(esc);
                i += width - 1;
                pos = i + 1;
            }
        }
    }
    // write remaining characters at the end of the string
    if(pos < s.len)
        em->write_(s.sub(pos));
    em->write_('"');
}


template<class Emitter>
void emit_scalar_squo_(Emitter *em, csubstr s, typename Emitter::indent_type ilevel)
{
    size_t pos = 0; // tracks the last character that was already written
    em->write_('\'');
    for(size_t i = 0; i < s.len; ++i)
    {
        if(s[i] == '\n')
        {
            em->write_(s.range(pos, i));  // write everything up to (excluding) this char
            //_c4dbgpf("newline at {}. writing ~~~{}~~~", i, s.range(pos, i));
            i = detail::emit_escaped_newlines_(em, s, i);
            //_c4dbgpf("newline --> {}", i);
            if(i < s.len)
                em->indent_(ilevel + 1);
            pos = i+1;
        }
        else if(s[i] == '\'')
        {
            csubstr sub = s.range(pos, i+1);
            //_c4dbgpf("squote at {}. writing ~~~{}~~~", i, sub);
            em->write_(sub); // write everything up to (including) this squote
            em->write_('\''); // write the squote again
            pos = i+1;
        }
    }
    // write remaining characters at the end of the string
    if(pos < s.len)
        em->write_(s.sub(pos));
    em->write_('\'');
}



inline C4_NODISCARD bool _is_indented_block(csubstr s, size_t prev, size_t i) noexcept
{
    if(prev == 0 && s.begins_with_any(" \t"))
        return true;
    const size_t pos = s.first_not_of('\n', i);
    return (pos != npos) && (s.str[pos] == ' ' || s.str[pos] == '\t');
}


template<class Emitter>
C4_NODISCARD size_t emit_indented_block_(Emitter *em, csubstr s, size_t i, typename Emitter::indent_type ilevel)
{
    //_c4dbgpf("indblock@i={} rem=[{}]~~~\n{}~~~", i, s.sub(i).len, s.sub(i));
    RYML_ASSERT_BASIC_(i > 0);
    RYML_ASSERT_BASIC_(s.str[i-1] == '\n');
    RYML_ASSERT_BASIC_(i < s.len);
    RYML_ASSERT_BASIC_(s.str[i] == ' ' || s.str[i] == '\t' || s.str[i] == '\n');
again:
    size_t pos = s.find("\n ", i);
    if(pos == npos)
        pos = s.find("\n\t", i);
    if(pos != npos)
    {
        ++pos;
        //_c4dbgpf("indblock line@i={} rem=[{}]~~~\n{}~~~", i, s.range(i, pos).len, s.range(i, pos));
        em->indent_(ilevel + 1);
        em->write_(s.range(i, pos));
        i = pos;
        goto again; // NOLINT
    }
    // consume the newlines after the indented block
    // to prevent them from being escaped
    pos = s.find('\n', i);
    if(pos != npos)
    {
        const size_t pos2 = s.first_not_of('\n', pos);
        pos = (pos2 != npos) ? pos2 : pos;
        //_c4dbgpf("indblock line@i={} rem=[{}]~~~\n{}~~~", i, s.range(i, pos).len, s.range(i, pos));
        em->indent_(ilevel + 1);
        em->write_(s.range(i, pos));
        i = pos;
    }
    return i;
}


template<class Emitter>
void emit_scalar_literal_(Emitter *em, csubstr s, typename Emitter::indent_type ilevel)
{
    RYML_ASSERT_BASIC_(s.find("\r") == csubstr::npos);
    csubstr trimmed = s.trimr('\n');
    const size_t numnewlines_at_end = s.len - trimmed.len;
    const bool is_newline_only = (trimmed.len == 0 && (s.len > 0));
    const bool explicit_indentation = s.triml("\n\r").begins_with_any(" \t");
    //
    em->write_('|');
    if(explicit_indentation)
        em->write_('2');
    //
    if(numnewlines_at_end > 1 || is_newline_only)
        em->write_('+');
    else if(numnewlines_at_end == 0)
        em->write_('-');
    //
    if(trimmed.len)
    {
        em->newl_();
        size_t pos = 0; // tracks the last character that was already written
        for(size_t i = 0; i < trimmed.len; ++i)
        {
            if(trimmed[i] != '\n')
                continue;
            // write everything up to this point
            csubstr since_pos = trimmed.range(pos, i+1); // include the newline
            em->indent_(ilevel + 1);
            em->write_(since_pos);
            pos = i+1; // already written
        }
        if(pos < trimmed.len)
        {
            em->indent_(ilevel + 1);
            em->write_(trimmed.sub(pos));
        }
    }
    for(size_t i = !is_newline_only; i < numnewlines_at_end; ++i)
        em->newl_();
}


template<class Emitter>
void emit_scalar_folded_(Emitter *em, csubstr s, typename Emitter::indent_type ilevel)
{
    RYML_ASSERT_BASIC_(s.find("\r") == csubstr::npos);
    csubstr trimmed = s.trimr('\n');
    const size_t numnewlines_at_end = s.len - trimmed.len;
    const bool is_newline_only = (trimmed.len == 0 && (s.len > 0));
    const bool explicit_indentation = s.triml("\n\r").begins_with_any(" \t");
    //
    em->write_('>');
    if(explicit_indentation)
        em->write_('2');
    //
    if(numnewlines_at_end == 0)
        em->write_('-');
    else if(numnewlines_at_end > 1 || is_newline_only)
        em->write_('+');
    //
    if(trimmed.len)
    {
        em->newl_();
        size_t pos = 0; // tracks the last character that was already written
        for(size_t i = 0; i < trimmed.len; ++i)
        {
            if(trimmed[i] != '\n')
                continue;
            // escape newline sequences
            if( ! detail::_is_indented_block(s, pos, i))
            {
                if(pos < i)
                {
                    em->indent_(ilevel + 1);
                    em->write_(s.range(pos, i));
                    i = detail::emit_escaped_newlines_(em, s, i);
                    pos = i + 1;
                }
                else
                {
                    if(i+1 < s.len)
                    {
                        if(s.str[i+1] == '\n')
                        {
                            ++i;
                            i = detail::emit_escaped_newlines_(em, s, i);
                            pos = i+1;
                        }
                        else
                        {
                            em->newl_();
                            pos = i+1;
                        }
                    }
                }
            }
            else // do not escape newlines in indented blocks
            {
                ++i;
                em->indent_(ilevel + 1);
                em->write_(s.range(pos, i));
                if(pos > 0 || !s.begins_with_any(" \t"))
                    i = detail::emit_indented_block_(em, s, i, ilevel);
                pos = i;
            }
        }
        if(pos < trimmed.len)
        {
            em->indent_(ilevel + 1);
            em->write_(trimmed.sub(pos));
        }
    }
    for(size_t i = !is_newline_only; i < numnewlines_at_end; ++i)
        em->newl_();
}


//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------
//-----------------------------------------------------------------------------

template<class Emitter>
C4_NODISCARD bool emit_json_maybe_write_naninf_(Emitter *em, csubstr s)
{
    switch(s.len)
    {
    case 3: case 4: case 5: // inf, nan, .nan, -.inf
    case 8: case 9: // infinity, -infinity
        break;
    default:
        return false;
    }
    const char first = s.str[0];
    csubstr rest = s.sub(1);
    if(s.len == 4 && first == '.')
    {
        if(scalar_is_inf3(rest.str))
            goto write_inf_positive; // NOLINT
        else if(scalar_is_nan3(rest.str))
            goto write_nan; // NOLINT
    }
    else if(first == '-' || first == '+') // begins with sign: must be inf
    {
        // match [-+].inf
        if((rest.len == 4 && rest.str[0] == '.' && scalar_is_inf3(rest.str + 1))
           // match [-+]inf
           || (rest.len == 3 && scalar_is_inf3(rest.str))
           // match [-+]infinity
           || (rest.len == 8 && (0 == memcmp(rest.str, "infinity", 8))))
        {
            if(first == '-')
                goto write_inf_negative; // NOLINT
            else
                goto write_inf_positive; // NOLINT
        }
    }
    else if(s.len == 8 && (0 == memcmp(s.str, "infinity", 8)))
    {
        goto write_inf_positive; // NOLINT
    }
    else if(s.len == 3)
    {
        if(scalar_is_inf3(s.str))
            goto write_inf_positive; // NOLINT
        else if(scalar_is_nan3(s.str))
            goto write_nan; // NOLINT
    }
    return false;
write_inf_positive:
    em->write_("\".inf\"");
    return true;
write_inf_negative:
    em->write_("\"-.inf\"");
    return true;
write_nan:
    em->write_("\".nan\"");
    return true;
}


template<class Emitter>
void emit_json_write_scalar_dquo_(Emitter *em, csubstr s)
{
    size_t pos = 0;
    em->write_('"');
    for(size_t i = 0; i < s.len; ++i)
    {
        switch(s.str[i])
        {
        case '"':
            em->write_(s.range(pos, i));
            em->write_("\\\"");
            pos = i + 1;
            break;
        case '\n':
            em->write_(s.range(pos, i));
            em->write_("\\n");
            pos = i + 1;
            break;
        case '\t':
            em->write_(s.range(pos, i));
            em->write_("\\t");
            pos = i + 1;
            break;
        case '\\':
            em->write_(s.range(pos, i));
            em->write_("\\\\");
            pos = i + 1;
            break;
        case '\r':
            em->write_(s.range(pos, i));
            em->write_("\\r");
            pos = i + 1;
            break;
        case '\b':
            em->write_(s.range(pos, i));
            em->write_("\\b");
            pos = i + 1;
            break;
        case '\f':
            em->write_(s.range(pos, i));
            em->write_("\\f");
            pos = i + 1;
            break;
        }
    }
    if(pos < s.len)
    {
        csubstr sub = s.sub(pos);
        em->write_(sub);
    }
    em->write_('"');
}


template<class Emitter>
void emit_json_write_number_(Emitter *em, csubstr s)
{
    if(s.is_integer())
    {
        em->write_(s);
    }
    else
    {
        if(s.begins_with('-') && s.len > 1)
        {
            csubstr rest = s.sub(1);
            if(rest.begins_with('.'))
            {
                em->write_("-0");
                em->write_(rest);
            }
            else if(rest.ends_with('.'))
            {
                em->write_(s);
                em->write_('0');
            }
            else
            {
                em->write_(s);
            }
        }
        else if(s.begins_with('.'))
        {
            em->write_('0');
            em->write_(s);
        }
        else if(s.ends_with('.'))
        {
            em->write_(s);
            em->write_('0');
        }
        else
        {
            em->write_(s);
        }
    }
}


} // namespace detail
} // namespace yml
} // namespace c4

#endif /* C4_YML_DETAIL_EMIT_SCALAR_HPP_ */
