#include <common.h>
#include <testing.h>
#include <stdbool.h>
#include <stddef.h>
#include "test_common.h"


// Test that skip_floating() skips exactly 'len' characters of 'str'
static bool skips(const char* str, size_t len)
{
    return skip_floating(str) == str + len;
}


// skip_floating() skips what may make up a number: an optional sign, digits,
// a '.' and digits, and 'E' or 'e' with an optional sign and digits. Every
// part may be left out, and nothing more is checked
static void test_skip_floating(void)
{
    TEST(skips("", 0));
    TEST(skips("1", 1));
    TEST(skips("123", 3));
    TEST(skips("123abc", 3));
    TEST(skips("+1", 2));
    TEST(skips("-12", 3));
    TEST(skips("1.5", 3));
    TEST(skips("1.", 2));
    TEST(skips(".5", 2));
    TEST(skips(".", 1));
    TEST(skips("1.5.6", 3));
    TEST(skips("1E5", 3));
    TEST(skips("1e5", 3));
    TEST(skips("1E+5", 4));
    TEST(skips("1E-5", 4));
    TEST(skips("2.5E-10x", 7));
    TEST(skips("1E", 2));
    TEST(skips("1E+", 3));
    TEST(skips("1E5E5", 3));
    TEST(skips("1E5.5", 3));

    // The parts may be left out, so these are skipped too
    TEST(skips("-", 1));
    TEST(skips("+", 1));
    TEST(skips("E5", 2));
    TEST(skips("-.E", 3));

    // Only one sign, and spaces are not skipped
    TEST(skips("--1", 1));
    TEST(skips("+-1", 1));
    TEST(skips(" 1", 0));
    TEST(skips("1 2", 1));
    TEST(skips("1 E5", 1));
    TEST(skips("abc", 0));
    TEST(skips("X1", 0));
}


void test_chars(void)
{
    test_skip_floating();

    static const char foo[] = "foo";
    static const char bar[] = "bar...\r";
    static const char baz[] = "baz..\n";

    TEST(skip_to_eol(foo) == foo + 3);
    TEST(skip_to_eol(bar) == bar + 6);
    TEST(skip_to_eol(baz) == baz + 5);
}
