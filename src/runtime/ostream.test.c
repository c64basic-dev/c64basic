#include <runtime/char.h>
#include <runtime/chars.h>
#include <runtime/ostream.h>
#include <testing.h>
#include <stdbool.h>
#include <stddef.h>
#include "test_runtime.h"


static char foo[] = "foo";


static struct {
    size_t len;
    char   str[64];
} formatted;


static void formatted_put(void* user, char ch)
{
    TEST(user == foo);
    TEST(formatted.len < sizeof(formatted.str));
    formatted.str[formatted.len++] = ch;
    formatted.str[formatted.len] = '\0';
}


static void formatted_clear(void)
{
    formatted.len = 0;
    formatted.str[0] = '\0';
}


static bool formatted_equals(const char* expect)
{
    return equals_zz(formatted.str, expect);
}


static ostream out = { formatted_put, foo };


void test_ostream(void)
{
    formatted_clear();
    oputc(&out, 'A');
    oputz(&out, "--");
    oputr(&out, range_z("bar"));
    TEST(formatted_equals("A--bar"));

    formatted_clear();
    oputi(&out, -42);
    oputc(&out, ' ');
    oputu(&out, 34);
    TEST(formatted_equals("-42 34"));

    formatted_clear();
    oprint(&out, "<$C_$Z,@$R>", 'A', "--", range_z("bar"));
    TEST(formatted_equals("<A_--,@bar>"));

    formatted_clear();

    oprint(&out, "$I $U $N $$.", -17, 42, (size_t)1234);
    TEST(formatted_equals("-17 42 1234 $."));

    formatted_clear();
    oprint(&out, "$L", (line_number)47);
    TEST(formatted_equals("47"));
    formatted_clear();
    oprint(&out, "$L", NO_LINE_NUMBER);
    TEST(formatted.len > 0);
    TEST(formatted.str[0] != '\n');
    TEST(!is_digit(formatted.str[0]));
}
