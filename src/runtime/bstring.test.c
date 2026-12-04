#include <runtime/bstring.h>
#include <runtime/chars.h>
#include <runtime/unicode.h>
#include <testing.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "test_runtime.h"


// String literal as a range, embedded NULs included
#define lit(str) range_n((str), sizeof(str) - 1)


// Strings alive when the current test started
static size_t live_at_start;


static void start(void)
{
    live_at_start = bstr_live();
}


// Every test must give back all it allocates
static void finish(void)
{
    TEST(bstr_live() == live_at_start);
}


// Make string from valid UTF-8 literal
static bstring make(char_range utf8)
{
    bstring str = NULL;
    TEST(bstr_from_utf8(&str, utf8));
    return str;
}


// Test if 'str' holds exactly 'expect'
static bool is(bstring str, char_range expect)
{
    char_range got = bstr_getr(str);
    return got.len == expect.len
        && memcmp(got.str, expect.str, got.len) == 0
        && bstr_getz(str)[got.len] == '\0';
}


static void test_empty(void)
{
    start();
    TEST(bstr_len(NULL) == 0);
    TEST(bstr_units(NULL) == 0);
    TEST(bstr_is_ascii(NULL));
    TEST(bstr_getr(NULL).len == 0);
    TEST(equals_zz(bstr_getz(NULL), ""));
    TEST(bstr_retain(NULL) == NULL);
    bstr_release(NULL);

    bstring str = NULL;
    TEST(bstr_from_utf8(&str, lit("")));
    TEST(str == NULL);
    TEST(bstr_from_ascii(lit("")) == NULL);
    TEST(bstr_from_utf8_lenient(lit("")) == NULL);
    TEST(bstr_concat(NULL, NULL) == NULL);
    finish();
}


static void test_create(void)
{
    start();
    bstring ascii = make(lit("Hello"));
    TEST(is(ascii, lit("Hello")));
    TEST(bstr_len(ascii) == 5 && bstr_units(ascii) == 5);
    TEST(bstr_is_ascii(ascii));

    // "æ€😀": 2 + 3 + 4 bytes, 3 code points
    bstring wide = make(lit("\xC3\xA6\xE2\x82\xAC\xF0\x9F\x98\x80"));
    TEST(bstr_len(wide) == 3 && bstr_units(wide) == 9);
    TEST(!bstr_is_ascii(wide));

    // NUL is a character like any other
    bstring nul = make(lit("a\0b"));
    TEST(bstr_len(nul) == 3);
    TEST(is(nul, lit("a\0b")));

    // Invalid UTF-8 is refused
    bstring bad = ascii;
    TEST(!bstr_from_utf8(&bad, lit("ab\xC3")));
    TEST(bad == NULL);
    TEST(!bstr_from_utf8(&bad, lit("\xED\xA0\x80")));

    bstring copy = bstr_from_ascii(lit("Hello"));
    TEST(bstr_equal(copy, ascii));
    TEST(copy != ascii);

    bstr_release(ascii);
    bstr_release(wide);
    bstr_release(nul);
    bstr_release(copy);
    finish();
}


static void test_lenient(void)
{
    start();
    bstring good = bstr_from_utf8_lenient(lit("ok \xC3\xA6"));
    TEST(is(good, lit("ok \xC3\xA6")));
    TEST(bstr_len(good) == 4);

    // A bad lead byte and its continuation bytes become one U+FFFD
    bstring bad = bstr_from_utf8_lenient(lit("a\xF8\x88\x80\x80\x80" "b\x80"));
    TEST(is(bad, lit("a\xEF\xBF\xBD" "b\xEF\xBF\xBD")));
    TEST(bstr_len(bad) == 4);
    TEST(bstr_at(bad, 1) == REPLACEMENT_CHARACTER);

    bstr_release(good);
    bstr_release(bad);
    finish();
}


static void test_single(void)
{
    start();
    bstring a = bstr_from_codepoint('A');
    bstring b = bstr_from_ascii(lit("A"));
    TEST(a == b);
    TEST(bstr_len(a) == 1 && is(a, lit("A")));

    // CHR$(0) is a string of one character
    bstring nul = bstr_from_codepoint(0);
    TEST(bstr_len(nul) == 1 && is(nul, lit("\0")));

    bstring euro = bstr_from_codepoint(0x20ACu);
    TEST(is(euro, lit("\xE2\x82\xAC")));
    TEST(bstr_len(euro) == 1);
    TEST(bstr_at(euro, 0) == 0x20ACu);

    // Single characters are never released, however often
    bstr_release(a);
    bstr_release(a);
    bstr_release(a);
    TEST(is(b, lit("A")));
    bstr_release(nul);
    bstr_release(euro);
    finish();
}


static void test_numbers(void)
{
    start();
    bstring i = bstr_from_integer(-42);
    bstring f = bstr_from_floating(0.5);
    TEST(is(i, lit("-42")));
    TEST(is(f, lit(".5")));
    bstr_release(i);
    bstr_release(f);
    finish();
}


// STR$ has a space or minus first and none after; VAL reads as the C64 does
static void test_str_val(void)
{
    start();
    bstring s = bstr_str(5);
    bstring m = bstr_str(-0.5);
    TEST(is(s, lit(" 5")));
    TEST(is(m, lit("-.5")));
    bstr_release(s);
    bstr_release(m);

    static const struct {
        const char* text;
        floating    value;
    } vals[] = {
        { "", 0 }, { "12", 12 }, { " 1 2 ", 12 }, { "12AB", 12 }, { "AB", 0 },
        { "-3.5", -3.5 }, { "+.5", 0.5 }, { ".", 0 }, { "-", 0 }, { "1E3", 1000 },
        { "1E", 1 }, { "1E+", 1 }, { "2e-1", 0.2 }, { "E5", 0 }, { "1.2.3", 1.2 },
        { "0x10", 0 }, { "INF", 0 }, { "--5", 0 }, { "1E-400", 0 },
    };
    for (size_t i = 0; i < sizeof(vals) / sizeof(vals[0]); ++i) {
        bstring str = make(range_z(vals[i].text));
        TEST(bstr_val(str) == vals[i].value);
        bstr_release(str);
    }
    static const struct {
        const char* text;
        floating    value;
        bool        whole;
    } texts[] = {
        { "", 0, true }, { " 1 2 ", 12, true }, { "12AB", 12, false }, { "-", 0, true },
        { "1E", 1, true }, { "1.2.3", 1.2, false }, { "\"5\"", 0, false }, { "5,", 5, false },
    };
    for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); ++i) {
        floating value = -1;
        TEST(text_val(range_z(texts[i].text), &value) == texts[i].whole);
        TEST(value == texts[i].value);
    }
    bstring big = make(lit("1E400"));
    TEST(bstr_val(big) > 1e308);
    bstr_release(big);
    finish();
}


static void test_references(void)
{
    start();
    bstring str = make(lit("shared"));
    TEST(bstr_retain(str) == str);
    bstr_release(str);
    TEST(is(str, lit("shared")));
    TEST(bstr_live() == live_at_start + 1);

    bstring var = NULL;
    bstr_set(&var, bstr_retain(str));
    TEST(var == str);
    bstr_set(&var, make(lit("other")));
    TEST(is(var, lit("other")));
    TEST(is(str, lit("shared")));
    bstr_set(&var, NULL);
    TEST(var == NULL);
    bstr_release(str);

    // Swapping moves values between owners without touching the counts
    bstring x = make(lit("x"));
    bstring y = make(lit("yy"));
    bstring old_x = x;
    bstring old_y = y;
    bstr_swap(&x, &y);
    TEST(x == old_y && y == old_x);
    TEST(is(x, lit("yy")) && is(y, lit("x")));
    bstr_swap(&x, &x);
    TEST(x == old_y);
    bstring none = NULL;
    bstr_swap(&x, &none);
    TEST(x == NULL && none == old_y);
    bstr_release(none);
    bstr_release(y);

    // Constants live forever and are not counted
    bstring k = bstr_constant(lit("constant"));
    TEST(bstr_live() == live_at_start);
    bstr_release(k);
    bstr_release(k);
    TEST(is(k, lit("constant")));
    finish();
}


static void test_concat(void)
{
    start();
    bstring a  = make(lit("ab"));
    bstring b  = make(lit("\xC3\xA6"));
    bstring ab = bstr_concat(a, b);
    TEST(is(ab, lit("ab\xC3\xA6")));
    TEST(bstr_len(ab) == 3);

    bstring same = bstr_concat(a, NULL);
    TEST(same == a);
    bstr_release(same);

    bstr_release(a);
    bstr_release(b);
    bstr_release(ab);
    finish();
}


static void test_append(void)
{
    start();
    bstring var = NULL;
    bstring x   = make(lit("x\xC3\xA6"));
    for (int i = 0; i < 1000; ++i) {
        bstr_append(&var, x);
    }
    TEST(bstr_len(var) == 2000);
    TEST(bstr_units(var) == 3000);
    TEST(bstr_at(var, 1999) == 0xE6u);
    TEST(bstr_at(var, 0) == 'x');

    // Never changes a string someone else holds
    bstring other = bstr_retain(var);
    bstr_append(&var, x);
    TEST(var != other);
    TEST(bstr_len(other) == 2000);
    TEST(bstr_len(var) == 2002);
    bstr_release(other);

    // Appending a string to itself
    bstring self = make(lit("ab"));
    bstr_append(&self, self);
    TEST(is(self, lit("abab")));
    bstr_append(&self, self);
    TEST(is(self, lit("abababab")));

    // To and from the empty string
    bstring empty = NULL;
    bstr_append(&empty, NULL);
    TEST(empty == NULL);
    bstr_append(&empty, x);
    TEST(empty == x);

    bstr_release(var);
    bstr_release(x);
    bstr_release(self);
    bstr_release(empty);
    finish();
}


static void test_substrings(void)
{
    start();
    bstring ascii = make(lit("HELLO"));
    bstring part;

    part = bstr_left(ascii, 2);
    TEST(is(part, lit("HE")));
    bstr_release(part);
    part = bstr_right(ascii, 3);
    TEST(is(part, lit("LLO")));
    bstr_release(part);
    part = bstr_mid(ascii, 1, 3);
    TEST(is(part, lit("ELL")));
    bstr_release(part);

    // Clamped like BASIC
    part = bstr_left(ascii, 99);
    TEST(part == ascii);
    bstr_release(part);
    part = bstr_right(ascii, 99);
    TEST(part == ascii);
    bstr_release(part);
    TEST(bstr_mid(ascii, 5, 1) == NULL);
    TEST(bstr_mid(ascii, 99, 1) == NULL);
    TEST(bstr_left(ascii, 0) == NULL);
    part = bstr_mid(ascii, 3, 99);
    TEST(is(part, lit("LO")));
    bstr_release(part);
    TEST(bstr_left(NULL, 3) == NULL);
    TEST(bstr_mid(NULL, 0, 3) == NULL);

    // "aæ€😀b"
    bstring wide = make(lit("a\xC3\xA6\xE2\x82\xAC\xF0\x9F\x98\x80" "b"));
    TEST(bstr_len(wide) == 5);
    part = bstr_mid(wide, 1, 3);
    TEST(is(part, lit("\xC3\xA6\xE2\x82\xAC\xF0\x9F\x98\x80")));
    TEST(bstr_len(part) == 3);
    bstr_release(part);
    part = bstr_right(wide, 2);
    TEST(is(part, lit("\xF0\x9F\x98\x80" "b")));
    bstr_release(part);
    part = bstr_left(wide, 2);
    TEST(is(part, lit("a\xC3\xA6")));
    bstr_release(part);

    // Walking with MID$ in both directions agrees with ASC
    static const codepoint expect[] = { 'a', 0xE6u, 0x20ACu, 0x1F600u, 'b' };
    for (size_t i = 0; i < 5; ++i) {
        part = bstr_mid(wide, i, 1);
        TEST(bstr_at(part, 0) == expect[i]);
        TEST(bstr_at(wide, i) == expect[i]);
        bstr_release(part);
    }
    for (size_t i = 5; i-- > 0; ) {
        TEST(bstr_at(wide, i) == expect[i]);
    }

    bstr_release(ascii);
    bstr_release(wide);
    finish();
}


static void test_compare(void)
{
    start();
    bstring abc  = make(lit("abc"));
    bstring abd  = make(lit("abd"));
    bstring ab   = make(lit("ab"));
    bstring ae   = make(lit("\xC3\xA6"));
    bstring abc2 = bstr_from_ascii(lit("abc"));

    TEST(bstr_compare(abc, abd) < 0);
    TEST(bstr_compare(abd, abc) > 0);
    TEST(bstr_compare(ab, abc) < 0);
    TEST(bstr_compare(abc, ab) > 0);
    TEST(bstr_compare(abc, abc2) == 0);
    TEST(bstr_compare(NULL, ab) < 0);
    TEST(bstr_compare(NULL, NULL) == 0);
    TEST(bstr_compare(abc, ae) < 0);    // 'a' < U+00E6

    TEST(bstr_equal(abc, abc2));
    TEST(!bstr_equal(abc, ab));
    TEST(bstr_equal(NULL, NULL));
    TEST(!bstr_equal(NULL, ab));

    bstr_release(abc);
    bstr_release(abd);
    bstr_release(ab);
    bstr_release(ae);
    bstr_release(abc2);
    finish();
}


void test_bstring(void)
{
    test_empty();
    test_create();
    test_lenient();
    test_single();
    test_numbers();
    test_str_val();
    test_references();
    test_concat();
    test_append();
    test_substrings();
    test_compare();
}
