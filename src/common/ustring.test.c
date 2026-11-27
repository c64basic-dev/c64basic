#include <common/ustring.h>
#include <runtime/chars.h>
#include <testing.h>
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include "test_common.h"


// Test the invariants of a ustring with the value 'str'
static void check(ustring s, char_range str)
{
    TEST(s != NULL);
    TEST(s->text.len == str.len);
    TEST(str.len == 0 || memcmp(s->text.str, str.str, str.len) == 0);
    TEST(s->text.str[s->text.len] == '\0');
    TEST(s->hash == ustr_hash(str));
}


// Equal values give the same pointer, different values different pointers
static void test_identity(void)
{
    ustring a1 = ustr_get_z("ABC");
    ustring a2 = ustr_get_z("ABC");
    ustring b  = ustr_get_z("ABD");
    ustring c  = ustr_get_z("AB");
    check(a1, range_z("ABC"));
    check(b, range_z("ABD"));
    check(c, range_z("AB"));
    TEST(a1 == a2);
    TEST(a1 != b);
    TEST(a1 != c);
    TEST(b != c);

    // The three ways to get one give the same
    TEST(ustr_get_n("ABCDEF", 3) == a1);
    static const char padded[] = "XABCX";
    TEST(ustr_get_r(range_n(padded + 1, 3)) == a1);
    TEST(ustr_get_r(range_z("ABC")) == a1);

    // Case matters
    TEST(ustr_get_z("abc") != a1);
}


// The empty string, and strings containing '\0'
static void test_special(void)
{
    ustring e1 = ustr_get_z("");
    ustring e2 = ustr_get_n(NULL, 0);
    check(e1, range_n("", 0));
    TEST(e1 == e2);
    TEST(e1->text.str != NULL);

    static const char nul1[] = { 'A', '\0', 'B' };
    static const char nul2[] = { 'A', '\0', 'C' };
    ustring n1 = ustr_get_n(nul1, sizeof(nul1));
    ustring n2 = ustr_get_n(nul2, sizeof(nul2));
    check(n1, range_n(nul1, sizeof(nul1)));
    TEST(n1 != n2);
    TEST(n1 == ustr_get_n(nul1, sizeof(nul1)));
    TEST(n1 != ustr_get_z("A"));
    TEST(ustr_get_z(nul1) == ustr_get_z("A"));
}


// A ustring owns its text: changing the source afterwards changes nothing
static void test_copy(void)
{
    char buf[] = "VARIABLE";
    ustring s = ustr_get_z(buf);
    TEST(s->text.str != buf);
    buf[0] = 'X';
    TEST(equals_rz(s->text, "VARIABLE"));
    TEST(ustr_get_z("VARIABLE") == s);
    TEST(ustr_get_z(buf) != s);
}


// The hash function is deterministic and not trivially constant
static void test_hash(void)
{
    TEST(ustr_hash(range_z("FOO")) == ustr_hash(range_n("FOOBAR", 3)));
    TEST(ustr_hash(range_z("FOO")) != ustr_hash(range_z("BAR")));
    TEST(ustr_hash(range_z("AB")) != ustr_hash(range_z("BA")));
    TEST(ustr_hash(range_n("A\0", 2)) != ustr_hash(range_n("A", 1)));
}


// Many strings: the table grows, and earlier ustrings stay valid and unique
static void test_many(void)
{
    enum { COUNT = 20000 };
    static ustring all[COUNT];
    char name[32];

    for (int i = 0; i < COUNT; ++i) {
        snprintf(name, sizeof(name), "N%d", i);
        all[i] = ustr_get_z(name);
        check(all[i], range_z(name));
    }
    for (int i = 0; i < COUNT; ++i) {
        snprintf(name, sizeof(name), "N%d", i);
        TEST(ustr_get_z(name) == all[i]);
        TEST(equals_rz(all[i]->text, name));
    }
    for (int i = 1; i < COUNT; ++i) {
        TEST(all[i] != all[i - 1]);
    }
}


void test_ustring(void)
{
    test_identity();
    test_special();
    test_copy();
    test_hash();
    test_many();
}
