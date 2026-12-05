#include <runtime/bstring.h>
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


static ostream out = { formatted_put, foo, 0, '\n', OSTREAM_PLAIN, 0 };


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

    oprint(&out, "$I $N $$.", (integer)-17, (size_t)1234);
    TEST(formatted_equals("-17 1234 $."));

    formatted_clear();
    oputf(&out, 1.5);
    oprint(&out, " $F $F", (floating)-0.25, (floating)1e10);
    TEST(formatted_equals("1.5 -.25 1E+10"));

    formatted_clear();
    bstring str = bstr_from_ascii(range_z("foo"));
    oputb(&out, str);
    oprint(&out, "[$B][$B]", str, (bstring)NULL);
    TEST(formatted_equals("foo[foo][]"));
    bstr_release(str);

    formatted_clear();
    oprint(&out, "$L", (line_number)47);
    TEST(formatted_equals("47"));
    formatted_clear();
    oprint(&out, "$L", NO_LINE_NUMBER);
    TEST(formatted.len > 0);
    TEST(formatted.str[0] != '\n');
    TEST(!is_digit(formatted.str[0]));

    location at;
    at.file = "bar.bas";
    at.line = 42;
    formatted_clear();
    oprint(&out, "$A", at);
    TEST(formatted_equals("bar.bas:42"));
    at.file = NULL;
    at.line = 17;
    formatted_clear();
    oprint(&out, "$A", at);
    TEST(formatted_equals("LINE 17"));

    // The column counts code points and goes back to 0 after a newline
    ostream col;
    ostream_init(&col, formatted_put, foo);
    formatted_clear();
    TEST(col.column == 0);
    oputz(&col, "AB");
    TEST(col.column == 2);
    oputc(&col, '\n');
    TEST(col.column == 0);
    oputz(&col, "x\xC3\xA6\xE2\x82\xAC");    // "x", U+00E6 and U+20AC
    TEST(col.column == 3);
    oputc(&col, '\r');
    TEST(col.column == 0);
    oprint(&col, "$I\t$Z\x7F", (integer)-12, "ab");    // TAB and DEL: no move
    TEST(col.column == 5);
    oprint(&col, "$$\n$N", (size_t)100);
    TEST(col.column == 3);
}
