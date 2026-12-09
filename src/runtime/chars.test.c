#include <runtime/chars.h>
#include <testing.h>
#include <float.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "test_runtime.h"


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
    // Back again: the sign, then the magnitude, which for INT64_MIN is one
    // more than INT64_MAX
    bool negative = str[0] == '-';
    uint64_t magnitude = 0;
    TEST(dec_to_uint64(&magnitude, range_z(str + negative)) == dec_ok);
    TEST(magnitude == (num < 0 ? 0u - (uint64_t)num : (uint64_t)num));
    TEST(negative == (num < 0));
}


static void test_uint_to_dec(uint64_t num, const char* dec)
{
    digit_buffer buf;
    const char* str = uint_to_dec(&buf, num);
    TEST(strlen(str) < sizeof(buf.data));
    TEST(equals_zz(str, dec));
    uint64_t back = 0;
    TEST(dec_to_uint64(&back, range_z(str)) == dec_ok);
    TEST(back == num);
}


static void test_float_to_dec(double num, const char* dec)
{
    digit_buffer buf;
    const char* str = float_to_dec(&buf, num);
    TEST(strlen(str) < sizeof(buf.data));
    TEST(equals_zz(str, dec));
}


static void test_float(void)
{
    // Zero, small integers and simple fractions
    test_float_to_dec(0.0, "0");
    test_float_to_dec(-0.0, "0");
    test_float_to_dec(1.0, "1");
    test_float_to_dec(-1.0, "-1");
    test_float_to_dec(100.0, "100");
    test_float_to_dec(-12.5, "-12.5");
    test_float_to_dec(0.5, ".5");
    test_float_to_dec(-0.5, "-.5");

    // Rounding to FLOAT_DIGITS hides the noise of binary fractions
    test_float_to_dec(0.1 + 0.2, ".3");
    test_float_to_dec(1.0 / 3.0, ".333333333");
    test_float_to_dec(2.0 / 3.0, ".666666667");
    test_float_to_dec(3.14159265358979, "3.14159265");

    // Fixed form from .01 up to what fits in FLOAT_DIGITS digits
    test_float_to_dec(0.01, ".01");
    test_float_to_dec(0.0123456789, ".0123456789");
    test_float_to_dec(123456789.0, "123456789");
    test_float_to_dec(123456789.4, "123456789");

    // Exponent form outside that
    test_float_to_dec(0.001, "1E-03");
    test_float_to_dec(-0.0099, "-9.9E-03");
    test_float_to_dec(1e9, "1E+09");
    test_float_to_dec(999999999.6, "1E+09");
    test_float_to_dec(1234567890.0, "1.23456789E+09");
    test_float_to_dec(1.5e-10, "1.5E-10");
    test_float_to_dec(1e100, "1E+100");
    test_float_to_dec(DBL_MAX, "1.79769313E+308");
    test_float_to_dec(-DBL_MAX, "-1.79769313E+308");
    test_float_to_dec(5e-324, "4.94065646E-324");

    // Not numbers, computed at run time to avoid errors from constant folding
    double zero = 0.0;
    double huge = DBL_MAX;
    test_float_to_dec(huge * 2.0, "INF");
    test_float_to_dec(-huge * 2.0, "-INF");
    test_float_to_dec(zero / zero, "NAN");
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

    test_float();
}


void test_chars(void)
{
    test_z();
    test_range();
    test_numeric();
}
