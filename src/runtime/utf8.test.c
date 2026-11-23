#include <runtime/unicode.h>
#include <runtime/utf8.h>
#include <runtime/util.h>
#include <testing.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "test_runtime.h"


// String literal and its length, embedded NULs included
#define with_len(str) (str), (sizeof(str) - 1)


// A decoded code point and the number of code units it took
typedef struct {
    codepoint code;
    size_t    len;
} decoded;


// Test if utf8_encode() writes exactly 'expect' for 'code'
static bool encodes_as(codepoint code, const char* expect, size_t len)
{
    char buf[UTF8_MAX_UNITS + 1];
    memset(buf, '#', sizeof(buf));
    return utf8_size(code) == len
        && utf8_encode(buf, code) == len
        && memcmp(buf, expect, len) == 0
        && buf[len] == '#';
}


// Test if utf8_decode() takes all of 'str' as 'expect'
static bool decodes_as(const char* str, size_t len, codepoint expect)
{
    codepoint code = 0;
    return utf8_decode(&code, str, len) == len && code == expect;
}


// Test if utf8_decode() rejects 'str'
static bool decode_fails(const char* str, size_t len)
{
    codepoint code = 0;
    return utf8_decode(&code, str, len) == 0 && code == REPLACEMENT_CHARACTER;
}


// Test if utf8_decode_reverse() rejects the end of 'str'
static bool reverse_fails(const char* str, size_t len)
{
    codepoint code = 0;
    return utf8_decode_reverse(&code, str + len, len) == 0
        && code == REPLACEMENT_CHARACTER;
}


// Test if decoding all of 'str' with utf8_decode_lenient() gives 'expect'
static bool lenient_is(const char* str, size_t len,
                       const decoded* expect, size_t count)
{
    while (count--) {
        codepoint code = 0;
        size_t    used = utf8_decode_lenient(&code, str, len);
        if (code != expect->code || used != expect->len) {
            return false;
        }
        str += used;
        len -= used;
        ++expect;
    }
    return len == 0;
}


static void test_encode(void)
{
    TEST(encodes_as(0, with_len("\0")));
    TEST(encodes_as(0x41u, with_len("A")));
    TEST(encodes_as(0x7Fu, with_len("\x7F")));
    TEST(encodes_as(0x80u, with_len("\xC2\x80")));
    TEST(encodes_as(0xE6u, with_len("\xC3\xA6")));
    TEST(encodes_as(0x7FFu, with_len("\xDF\xBF")));
    TEST(encodes_as(0x800u, with_len("\xE0\xA0\x80")));
    TEST(encodes_as(0x20ACu, with_len("\xE2\x82\xAC")));
    TEST(encodes_as(0xD7FFu, with_len("\xED\x9F\xBF")));
    TEST(encodes_as(0xE000u, with_len("\xEE\x80\x80")));
    TEST(encodes_as(0xFFFDu, with_len("\xEF\xBF\xBD")));
    TEST(encodes_as(0xFFFFu, with_len("\xEF\xBF\xBF")));
    TEST(encodes_as(0x10000u, with_len("\xF0\x90\x80\x80")));
    TEST(encodes_as(0x1F600u, with_len("\xF0\x9F\x98\x80")));
    TEST(encodes_as(0x10FFFFu, with_len("\xF4\x8F\xBF\xBF")));

    // Invalid code points are not encoded
    TEST(encodes_as(0xD800u, "", 0));
    TEST(encodes_as(0xDFFFu, "", 0));
    TEST(encodes_as(0x110000u, "", 0));
    TEST(encodes_as(0xFFFFFFFFu, "", 0));
}


static void test_decode(void)
{
    TEST(decodes_as(with_len("\0"), 0));
    TEST(decodes_as(with_len("A"), 0x41u));
    TEST(decodes_as(with_len("\xC3\xA6"), 0xE6u));
    TEST(decodes_as(with_len("\xE2\x82\xAC"), 0x20ACu));
    TEST(decodes_as(with_len("\xEF\xBF\xBD"), REPLACEMENT_CHARACTER));
    TEST(decodes_as(with_len("\xF4\x8F\xBF\xBF"), MAX_CODEPOINT));

    // Only the first code point is decoded
    codepoint code = 0;
    TEST(utf8_decode(&code, with_len("\xC3\xA6" "A")) == 2 && code == 0xE6u);

    // Nothing to decode
    TEST(decode_fails("", 0));
    TEST(decode_fails(NULL, 0));

    // Overlong
    TEST(decode_fails(with_len("\xC0\x80")));
    TEST(decode_fails(with_len("\xC1\xBF")));
    TEST(decode_fails(with_len("\xE0\x80\x80")));
    TEST(decode_fails(with_len("\xE0\x9F\xBF")));
    TEST(decode_fails(with_len("\xF0\x80\x80\x80")));
    TEST(decode_fails(with_len("\xF0\x8F\xBF\xBF")));

    // Surrogates and values above MAX_CODEPOINT
    TEST(decode_fails(with_len("\xED\xA0\x80")));
    TEST(decode_fails(with_len("\xED\xBF\xBF")));
    TEST(decode_fails(with_len("\xF4\x90\x80\x80")));
    TEST(decode_fails(with_len("\xF5\x80\x80\x80")));

    // Not a lead byte, or the obsolete 5- and 6-byte forms of RFC 2279
    TEST(decode_fails(with_len("\x80")));
    TEST(decode_fails(with_len("\xBF")));
    TEST(decode_fails(with_len("\xF8\x88\x80\x80\x80")));
    TEST(decode_fails(with_len("\xFC\x84\x80\x80\x80\x80")));
    TEST(decode_fails(with_len("\xFE")));
    TEST(decode_fails(with_len("\xFF")));

    // Missing continuation bytes, whether cut off by 'max' or not there
    TEST(decode_fails(with_len("\xC3")));
    TEST(decode_fails(with_len("\xE2\x82")));
    TEST(decode_fails(with_len("\xF0\x9F\x98")));
    TEST(decode_fails("\xC3\xA6", 1));
    TEST(decode_fails(with_len("\xC3" "A")));
    TEST(decode_fails(with_len("\xE2" "A\xAC")));
}


static void test_lenient(void)
{
    // Valid input decodes as with utf8_decode()
    static const decoded valid[] = {
        { 0x41u, 1 }, { 0, 1 }, { 0xE6u, 2 }, { 0x20ACu, 3 },
        { REPLACEMENT_CHARACTER, 3 }, { 0x1F600u, 4 },
    };
    TEST(lenient_is(with_len("A\0\xC3\xA6\xE2\x82\xAC\xEF\xBF\xBD\xF0\x9F\x98\x80"),
                    valid, elements(valid)));

    // Stray continuation bytes are replaced together
    static const decoded stray[] = {
        { 0x41u, 1 }, { REPLACEMENT_CHARACTER, 2 }, { 0x42u, 1 },
    };
    TEST(lenient_is(with_len("A\x80\xBF" "B"), stray, elements(stray)));

    // So are continuation bytes after a valid sequence
    static const decoded after[] = {
        { 0xE6u, 2 }, { REPLACEMENT_CHARACTER, 1 },
    };
    TEST(lenient_is(with_len("\xC3\xA6\x80"), after, elements(after)));

    // A sequence cut short is replaced, and decoding goes on with the next
    // lead byte
    static const decoded cut[] = {
        { REPLACEMENT_CHARACTER, 3 }, { 0x41u, 1 },
        { REPLACEMENT_CHARACTER, 2 }, { 0x20ACu, 3 },
    };
    TEST(lenient_is(with_len("\xF0\x9F\x98" "A\xE2\x82\xE2\x82\xAC"),
                    cut, elements(cut)));

    // Overlong encodings, surrogates and values above MAX_CODEPOINT take one
    // replacement each
    static const decoded bad_value[] = {
        { REPLACEMENT_CHARACTER, 2 }, { REPLACEMENT_CHARACTER, 3 },
        { REPLACEMENT_CHARACTER, 4 },
    };
    TEST(lenient_is(with_len("\xC0\x80\xED\xA0\x80\xF4\x90\x80\x80"),
                    bad_value, elements(bad_value)));

    // Obsolete and impossible lead bytes take all continuation bytes along
    static const decoded bad_lead[] = {
        { REPLACEMENT_CHARACTER, 5 }, { REPLACEMENT_CHARACTER, 6 },
        { REPLACEMENT_CHARACTER, 2 }, { REPLACEMENT_CHARACTER, 1 },
    };
    TEST(lenient_is(with_len("\xF8\x88\x80\x80\x80\xFC\x84\x80\x80\x80\x80"
                             "\xFE\x80\xFF"),
                    bad_lead, elements(bad_lead)));

    // A replacement may span more than UTF8_MAX_UNITS
    static const decoded longer[] = {
        { REPLACEMENT_CHARACTER, 11 }, { 0x41u, 1 },
    };
    TEST(lenient_is(with_len("\xC0\x80\x80\x80\x80\x80\x80\x80\x80\x80\x80" "A"),
                    longer, elements(longer)));

    // 'max' is respected
    codepoint code = 0;
    TEST(utf8_decode_lenient(&code, "\x80\x80\x80", 2) == 2);
    TEST(code == REPLACEMENT_CHARACTER);
    code = 0;
    TEST(utf8_decode_lenient(&code, "\xC3\xA6", 1) == 1);
    TEST(code == REPLACEMENT_CHARACTER);
    code = 0;
    TEST(utf8_decode_lenient(&code, NULL, 0) == 0);
    TEST(code == REPLACEMENT_CHARACTER);
}


static void test_reverse(void)
{
    static const char str[] = "A\0\xC3\xA6\xE2\x82\xAC\xF0\x9F\x98\x80";
    static const decoded expect[] = {
        { 0x1F600u, 4 }, { 0x20ACu, 3 }, { 0xE6u, 2 }, { 0, 1 }, { 0x41u, 1 },
    };
    const char* end = str + sizeof(str) - 1;
    size_t      len = sizeof(str) - 1;
    for (size_t i = 0; i < elements(expect); ++i) {
        codepoint code = 0;
        size_t    used = utf8_decode_reverse(&code, end, len);
        TEST(code == expect[i].code);
        TEST(used == expect[i].len);
        end -= used;
        len -= used;
    }
    TEST(len == 0);
    TEST(reverse_fails(str, 0));

    TEST(reverse_fails(with_len("\x80")));
    TEST(reverse_fails(with_len("A\x80")));
    TEST(reverse_fails(with_len("\xC3")));
    TEST(reverse_fails(with_len("\xF0\x9F\x98")));
    TEST(reverse_fails(with_len("\xC3\xA6\x80")));
    TEST(reverse_fails(with_len("\xF0\x80\x80\x80\x80")));
    TEST(reverse_fails(with_len("\xC0\x80")));
    TEST(reverse_fails(with_len("\xED\xA0\x80")));

    // 'max' is respected
    codepoint code = 0;
    TEST(utf8_decode_reverse(&code, str + 4, 1) == 0);
    TEST(code == REPLACEMENT_CHARACTER);
}


// Every valid code point survives encoding and all three ways of decoding,
// and every invalid one near the edges is refused
static void test_round_trip(void)
{
    for (codepoint code = 0; code <= MAX_CODEPOINT + 1; ++code) {
        char   buf[UTF8_MAX_UNITS];
        size_t len = utf8_encode(buf, code);
        if (!codepoint_valid(code)) {
            TEST(len == 0);
            continue;
        }
        TEST(len >= 1 && len <= UTF8_MAX_UNITS);
        TEST(len == utf8_size(code));

        codepoint back = 0;
        TEST(utf8_decode(&back, buf, len) == len && back == code);
        back = 0;
        TEST(utf8_decode_lenient(&back, buf, len) == len && back == code);
        back = 0;
        TEST(utf8_decode_reverse(&back, buf + len, len) == len && back == code);
    }
}


void test_utf8(void)
{
    test_encode();
    test_decode();
    test_lenient();
    test_reverse();
    test_round_trip();
}
