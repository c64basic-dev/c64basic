#include <runtime/chars.h>
#include <testing.h>
#include "test_runtime.h"
#include <stdint.h>
#include <string.h>


static void test_z(void)
{
    TEST(equals_zz("", ""));
    TEST(equals_zz("foo", "foo"));
    TEST(!equals_zz("foo", "foo!"));
    TEST(!equals_zz("foo", "!foo"));

    TEST(equals_zn("", "", 0));
    TEST(equals_zn("", NULL, 0));
    TEST(equals_zn("foo", "foo", 3));
    TEST(equals_zn("foo", "foo!", 3));
    TEST(!equals_zn("foo", "!foo", 3));

    TEST(iequals_zz("foo", "foo"));
    TEST(iequals_zz("fOO", "Foo"));
    TEST(!iequals_zz("fOO", "Foo!"));
    TEST(!iequals_zz("!fOO", "Foo!"));
}


static void test_range(void)
{
    static const char einstein[] = "einstein";

    char_range foo = { "foobar", 3 };
    TEST(equals_rz(foo, "foo"));
    TEST(!equals_rz(foo, "fo"));
    TEST(!equals_rz(foo, "foo!"));

    char_range bar = range_z("bar");
    TEST(equals_rz(bar, "bar"));

    char_range baz = range_n("baz!", 3);
    TEST(equals_rz(baz, "baz"));

    char_range be;
    be = range_begin_end(einstein,einstein);
    TEST(equals_rz(be, ""));
    be = range_begin_end(einstein, einstein + 5);
    TEST(equals_rz(be, "einst"));

    TEST(iequals_rz(range_z("foo"), "foo"));
    TEST(iequals_rz(range_z("fOO"), "Foo"));
    TEST(!iequals_rz(range_z("fOO"), "Foo!"));
    TEST(!iequals_rz(range_z("!fOO"), "Foo!"));
}


static void test_hex(void)
{
    digit_buffer buf;
    const char*  str;

    str = uint8_to_hex(&buf, 7);
    TEST(equals_zz(str, "07"));
    str = uint8_to_hex(&buf, 0xF4u);
    TEST(equals_zz(str, "F4"));
    str = uint16_to_hex(&buf, 0x123u);
    TEST(equals_zz(str, "0123"));
    str = uint16_to_hex(&buf, 0x079Fu);
    TEST(equals_zz(str, "079F"));
    str = uint32_to_hex(&buf, 0xBA987Fu);
    TEST(equals_zz(str, "00BA987F"));
    str = uint32_to_hex(&buf, 0xCDBA987Fu);
    TEST(equals_zz(str, "CDBA987F"));
}


static void test_int_to_dec(int64_t num, const char* dec)
{
    digit_buffer buf;
    const char* str = int_to_dec(&buf, num);
    TEST(strlen(str) < sizeof(buf.data));
    TEST(equals_zz(str, dec));
    // TODO: convert back
}


static void test_uint_to_dec(uint64_t num, const char* dec)
{
    digit_buffer buf;
    const char* str = uint_to_dec(&buf, num);
    TEST(strlen(str) < sizeof(buf.data));
    TEST(equals_zz(str, dec));
    // TODO: convert back
}


static void test_numeric(void)
{
    test_hex();

    test_int_to_dec(-42, "-42");
    test_int_to_dec(0, "0");
    test_int_to_dec(42, "42");
    test_int_to_dec(INT64_MIN, "-9223372036854775808");
    test_int_to_dec(INT64_MAX,  "9223372036854775807");

    test_uint_to_dec(0, "0");
    test_uint_to_dec(42, "42");
    test_uint_to_dec(UINT64_MAX, "18446744073709551615");
}


void test_chars(void)
{
    test_z();
    test_range();
    test_numeric();
}
