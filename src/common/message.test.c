#include <common/cbuffer.h>
#include <common/init.h>
#include <common/message.h>
#include <runtime.h>
#include <testing.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include "test_common.h"


// Messages are written here during the tests
static char_buffer written;
static ostream written_stream;


// Test if exactly 'expect' has been written since last time, and start over
static bool written_equals(const char* expect)
{
    bool equal = equals_zz(cbuf_getz(&written), expect);
    cbuf_clear(&written);
    return equal;
}


// Information and warnings are written, and the program goes on
static void test_report(void)
{
    size_t infos = common.msg.counts[m_info];
    size_t warnings = common.msg.counts[m_warning];

    msg_begin(m_info, NULL);
    msg_print("Hello $Z", "world");
    msg_report();
    TEST(written_equals("info: Hello world\n"));

    location loc = { "PROG", 120 };
    msg_begin(m_warning, &loc);
    msg_print("$I", (integer)-5);
    msg_print(" and $N", (size_t)7);
    oputz(msg_stream(), "!");
    msg_source("10 PRINT X", 9);
    msg_report();
    TEST(written_equals("10 PRINT X\n"
                        "         ^\n"
                        "PROG:120: warning: -5 and 7!\n"));

    location no_file = { NULL, 10 };
    msg_begin(m_info, &no_file);
    msg_print("No file");
    msg_report();
    TEST(written_equals("LINE 10: info: No file\n"));

    TEST(common.msg.counts[m_info] == infos + 2);
    TEST(common.msg.counts[m_warning] == warnings + 1);
}


// '^' is placed by counting code points, not bytes, and tabs are kept
static void test_column(void)
{
    msg_begin(m_warning, NULL);
    msg_source("A$=\"\xc3\x86\xc3\x98\":\tB", 11);
    msg_print("Look here");
    msg_report();
    TEST(written_equals("A$=\"\xc3\x86\xc3\x98\":\tB\n"
                        "        \t^\n"
                        "warning: Look here\n"));
}


// When interactive, the source line is not written, and an error goes on at
// common.on_error
static void test_interactive(void)
{
    size_t errors = common.msg.counts[m_error];
    common.interactive = true;
    if (setjmp(common.on_error) == 0) {
        msg_begin(m_error, NULL);
        msg_source("PRINT 1+", 8);
        msg_print("Bad");
        msg_report();
        TEST(false);    // Not reached
    }
    common.interactive = false;
    TEST(written_equals("        ^\n"
                        "error: Bad\n"));
    TEST(common.msg.counts[m_error] == errors + 1);
}


// Warnings can be hidden or turned into errors
static void test_warning_mode(void)
{
    size_t warnings = common.msg.counts[m_warning];

    common.msg.warning_mode = msg_warnings_hide;
    msg_begin(m_warning, NULL);
    msg_print("Hidden");
    msg_report();
    TEST(written_equals(""));
    TEST(common.msg.counts[m_warning] == warnings);

    // Other classes are not affected
    msg_begin(m_info, NULL);
    msg_print("Shown");
    msg_report();
    TEST(written_equals("info: Shown\n"));

    common.msg.warning_mode = msg_warnings_as_errors;
    common.interactive = true;
    if (setjmp(common.on_error) == 0) {
        msg_begin(m_warning, NULL);
        msg_print("Now an error");
        msg_report();
        TEST(false);    // Not reached
    }
    common.interactive = false;
    TEST(written_equals("error: Now an error\n"));

    common.msg.warning_mode = msg_warnings_show;
}


// The one-call functions
static void test_shorthands(void)
{
    location loc = { "PROG", 20 };

    msg_info("Note $C", 'A');
    TEST(written_equals("info: Note A\n"));
    msg_warning("$N problems", (size_t)3);
    TEST(written_equals("warning: 3 problems\n"));
    msg_info_at(loc, "Here");
    TEST(written_equals("PROG:20: info: Here\n"));
    msg_warning_at(loc, "And here");
    TEST(written_equals("PROG:20: warning: And here\n"));

    common.interactive = true;
    if (setjmp(common.on_error) == 0) {
        msg_error("Cannot open $Z", "PROG");
        TEST(false);    // Not reached
    }
    TEST(written_equals("error: Cannot open PROG\n"));
    if (setjmp(common.on_error) == 0) {
        msg_error_at(loc, "RETURN without GOSUB");
        TEST(false);    // Not reached
    }
    common.interactive = false;
    TEST(written_equals("PROG:20: error: RETURN without GOSUB\n"));
}


// Tests of message.c
void test_message(void)
{
    ostream* saved = common.msg.out;
    cbuf_init(&written, 0);
    cbuf_ostream(&written_stream, &written);
    common.msg.out = &written_stream;

    test_report();
    test_column();
    test_interactive();
    test_warning_mode();
    test_shorthands();

    common.msg.out = saved;
    cbuf_free(&written);
}
