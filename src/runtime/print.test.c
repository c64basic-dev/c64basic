#include <runtime/ostream.h>
#include <runtime/print.h>
#include <testing.h>
#include <stdbool.h>
#include <stddef.h>
#include "test_runtime.h"


// What was written
static struct {
    size_t len;
    char   str[64];
} written;


static void written_put(void* user, char ch)
{
    unused(user);
    TEST(written.len + 1 < sizeof(written.str));
    written.str[written.len++] = ch;
    written.str[written.len] = '\0';
}


static ostream out = { written_put, NULL, 0, '\n', OSTREAM_PLAIN, 0 };


// Whether 'expect' was written since the last call, which clears it
static bool wrote(const char* expect)
{
    bool same = equals_zz(written.str, expect);
    written.len = 0;
    written.str[0] = '\0';
    return same;
}


// Numbers have a space or minus before and a space after; the column follows
static void test_print_number(void)
{
    print_number(&out, 3);
    print_number(&out, -2.5);
    print_number(&out, 0);
    TEST(wrote(" 3 -2.5  0 "));
    TEST(out.column == 11);
    print_newline(&out);
    TEST(wrote("\n") && out.column == 0);
}


// A program ends at the beginning of a line
static void test_print_finish(void)
{
    print_finish(&out);
    TEST(wrote(""));
    print_number(&out, 1);
    print_finish(&out);
    TEST(wrote(" 1 \n") && out.column == 0);
}


// The comma goes on to the next multiple of 10, always at least one space;
// TAB to its column unless past it; SPC writes its spaces
static void test_print_spacing(void)
{
    print_comma(&out);
    TEST(wrote("          ") && out.column == 10);
    oputc(&out, 'A');
    print_comma(&out);
    TEST(wrote("A         ") && out.column == 20);
    print_tab(&out, 25);
    TEST(wrote("     ") && out.column == 25);
    print_tab(&out, 3);
    TEST(wrote("") && out.column == 25);
    print_spc(&out, 2);
    TEST(wrote("  ") && out.column == 27);
    print_spc(&out, 0);
    TEST(wrote(""));
    print_newline(&out);
    TEST(wrote("\n"));
}


// Tests of print.c
void test_print(void)
{
    test_print_number();
    test_print_finish();
    test_print_spacing();
}

