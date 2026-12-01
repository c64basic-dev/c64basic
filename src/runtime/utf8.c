#include <runtime/unicode.h>
#include <runtime/utf8.h>
#include <runtime/util.h>
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>


// Test if 'unit' is a continuation byte, 10xxxxxx
static inline bool is_continuation(unsigned char unit)
{
    return (unit & 0xC0u) == 0x80u;
}


// Decode the well-formed sequence at 'pos' into 'code'. Returns its length,
// or 0 if 'max' is 0, or the sequence is not well-formed, is overlong, does
// not fit within 'max', or encodes a surrogate or a value above MAX_CODEPOINT.
// 'code' is left alone when 0 is returned
static size_t decode(codepoint* code, const unsigned char* pos, size_t max)
{
    if (max == 0) {
        return 0;
    }

    unsigned char lead = pos[0];
    size_t        len;
    codepoint     min;
    codepoint     value;
    if (lead < 0x80u) {
        *code = lead;
        return 1;
    } else if ((lead & 0xE0u) == 0xC0u) {
        len   = 2;
        min   = 0x80u;
        value = lead & 0x1Fu;
    } else if ((lead & 0xF0u) == 0xE0u) {
        len   = 3;
        min   = 0x800u;
        value = lead & 0x0Fu;
    } else if ((lead & 0xF8u) == 0xF0u) {
        len   = 4;
        min   = 0x10000u;
        value = lead & 0x07u;
    } else {
        return 0;
    }

    if (len > max) {
        return 0;
    }
    for (size_t i = 1; i < len; ++i) {
        if (!is_continuation(pos[i])) {
            return 0;
        }
        value = (value << 6) | (pos[i] & 0x3Fu);
    }
    if (value < min || !codepoint_valid(value)) {
        return 0;
    }
    *code = value;
    return len;
}


// See utf8_size() in utf8.h
RT_STATIC size_t utf8_size_long(codepoint code)
{
    assert(code >= 0x80u);
    if (code < 0x800u) {
        return 2;
    }
    if (!codepoint_valid(code)) {
        return 0;
    }
    if (code < 0x10000u) {
        return 3;
    }
    return 4;
}


// See utf8_encode() in utf8.h
RT_STATIC size_t utf8_encode_long(char* begin, codepoint code)
{
    assert(code >= 0x80u);
    unsigned char* pos = (unsigned char*)begin;
    size_t         len = utf8_size_long(code);
    switch (len) {
        case 2:
            pos[0] = (unsigned char)(0xC0u | (code >> 6));
            pos[1] = (unsigned char)(0x80u | (code & 0x3Fu));
            break;
        case 3:
            pos[0] = (unsigned char)(0xE0u | (code >> 12));
            pos[1] = (unsigned char)(0x80u | ((code >> 6) & 0x3Fu));
            pos[2] = (unsigned char)(0x80u | (code & 0x3Fu));
            break;
        case 4:
            pos[0] = (unsigned char)(0xF0u | (code >> 18));
            pos[1] = (unsigned char)(0x80u | ((code >> 12) & 0x3Fu));
            pos[2] = (unsigned char)(0x80u | ((code >> 6) & 0x3Fu));
            pos[3] = (unsigned char)(0x80u | (code & 0x3Fu));
            break;
    }
    return len;
}


// See utf8_decode() in utf8.h
RT_STATIC size_t utf8_decode_long(codepoint* code, const char* begin, size_t max)
{
    assert(max == 0 || (unsigned char)*begin >= 0x80u);
    size_t len = decode(code, (const unsigned char*)begin, max);
    if (len == 0) {
        *code = REPLACEMENT_CHARACTER;
    }
    return len;
}


// See utf8_decode_lenient() in utf8.h
RT_STATIC size_t utf8_decode_lenient_long(codepoint* code, const char* begin, size_t max)
{
    assert(max == 0 || (unsigned char)*begin >= 0x80u);
    const unsigned char* pos = (const unsigned char*)begin;
    size_t               len = decode(code, pos, max);
    if (len == 0) {
        *code = REPLACEMENT_CHARACTER;
        if (max) {
            len = 1;
            while (len < max && is_continuation(pos[len])) {
                ++len;
            }
        }
    }
    return len;
}


// See utf8_decode_reverse() in utf8.h
RT_STATIC size_t utf8_decode_reverse_long(codepoint* code, const char* end, size_t max)
{
    assert(max == 0 || (unsigned char)end[-1] >= 0x80u);
    const unsigned char* pos = (const unsigned char*)end;
    size_t               len = 0;
    while (len < max && len < UTF8_MAX_UNITS) {
        ++len;
        if (!is_continuation(*(pos - len))) {
            if (decode(code, pos - len, len) == len) {
                return len;
            }
            break;
        }
    }
    *code = REPLACEMENT_CHARACTER;
    return 0;
}
