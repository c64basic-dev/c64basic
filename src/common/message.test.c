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
    size_t infos = common.msg.counts[msg_class_info];
    size_t warnings = common.msg.counts[msg_class_warning];

    msg_begin(msg_class_info, NULL);
    msg_print("Hello $Z", "world");
    msg_report();
    TEST(written_equals("info: Hello world\n"));

    location loc = { "PROG", 120 };
    msg_begin(msg_class_warning, &loc);
    msg_print("$I", (integer)-5);
    msg_print(" and $N", (size_t)7);
    oputz(msg_stream(), "!");
    msg_source("10 PRINT X", 9);
    msg_report();
    TEST(written_equals("10 PRINT X\n"
                        "         ^\n"
                        "PROG:120: warning: -5 and 7!\n"));

    location no_file = { NULL, 10 };
    msg_begin(msg_class_info, &no_file);
    msg_print("No file");
    msg_report();
    TEST(written_equals("LINE 10: info: No file\n"));

    TEST(common.msg.counts[msg_class_info] == infos + 2);
    TEST(common.msg.counts[msg_class_warning] == warnings + 1);
}


// '^' is placed by counting code points, not bytes, and tabs are kept
static void test_column(void)
{
    msg_begin(msg_class_warning, NULL);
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
    size_t errors = common.msg.counts[msg_class_error];
    jmp_buf here;
    jmp_buf* outer = common.on_error;
    common.on_error = &here;
    common.interactive = true;
    if (setjmp(here) == 0) {
        msg_begin(msg_class_error, NULL);
        msg_source("PRINT 1+", 8);
        msg_print("Bad");
        msg_report();
        TEST(false);    // Not reached
    }
    common.interactive = false;
    common.on_error = outer;
    TEST(written_equals("        ^\n"
                        "error: Bad\n"));
    TEST(common.msg.counts[msg_class_error] == errors + 1);
}


// A line of the program is written even when interactive, as it is usually
// not on the screen
static void test_prog_line(void)
{
    common.interactive = true;
    msg_begin(msg_class_warning, NULL);
    msg_prog_line("40 PRINT A(1,2)", 9);
    msg_print("Look here");
    msg_report();
    msg_begin(msg_class_warning, NULL);
    msg_source("PRINT A", 6);
    msg_print("And here");
    msg_report();
    common.interactive = false;
    TEST(written_equals("40 PRINT A(1,2)\n"
                        "         ^\n"
                        "warning: Look here\n"
                        "      ^\n"
                        "warning: And here\n"));
}


// Handlers nest: an error goes to the innermost one, which can pass it on to
// the one outside it
static void test_nested(void)
{
    // Static, as they are changed after setjmp() and used after longjmp()
    static int inner_caught;
    static int outer_caught;
    inner_caught = 0;
    outer_caught = 0;

    jmp_buf* saved = common.on_error;
    jmp_buf outer_here;
    common.on_error = &outer_here;
    common.interactive = true;
    if (setjmp(outer_here) == 0) {

        // Caught by the inner handler, which puts the outer one back
        jmp_buf* outer = common.on_error;
        jmp_buf here;
        common.on_error = &here;
        if (setjmp(here) == 0) {
            msg_error("First");
            TEST(false);    // Not reached
        } else {
            ++inner_caught;
        }
        common.on_error = outer;
        TEST(common.on_error == &outer_here);

        // Passed on to the outer handler
        jmp_buf here2;
        common.on_error = &here2;
        if (setjmp(here2) == 0) {
            msg_error("Second");
            TEST(false);    // Not reached
        } else {
            ++inner_caught;
            common.on_error = outer;
            longjmp(*outer, 1);
        }
        TEST(false);    // Not reached
    } else {
        ++outer_caught;
    }
    common.interactive = false;
    common.on_error = saved;

    TEST(inner_caught == 2);
    TEST(outer_caught == 1);
    TEST(written_equals("error: First\nerror: Second\n"));
}


// Warnings can be hidden or turned into errors
static void test_warning_mode(void)
{
    size_t warnings = common.msg.counts[msg_class_warning];

    common.msg.warning_mode = msg_warnings_hide;
    msg_begin(msg_class_warning, NULL);
    msg_print("Hidden");
    msg_report();
    TEST(written_equals(""));
    TEST(common.msg.counts[msg_class_warning] == warnings);

    // Other classes are not affected
    msg_begin(msg_class_info, NULL);
    msg_print("Shown");
    msg_report();
    TEST(written_equals("info: Shown\n"));

    common.msg.warning_mode = msg_warnings_as_errors;
    jmp_buf here;
    jmp_buf* outer = common.on_error;
    common.on_error = &here;
    common.interactive = true;
    if (setjmp(here) == 0) {
        msg_begin(msg_class_warning, NULL);
        msg_print("Now an error");
        msg_report();
        TEST(false);    // Not reached
    }
    common.interactive = false;
    common.on_error = outer;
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

    jmp_buf here;
    jmp_buf* outer = common.on_error;
    common.on_error = &here;
    common.interactive = true;
    if (setjmp(here) == 0) {
        msg_error("Cannot open $Z", "PROG");
        TEST(false);    // Not reached
    }
    TEST(written_equals("error: Cannot open PROG\n"));
    if (setjmp(here) == 0) {
        msg_error_at(loc, "RETURN without GOSUB");
        TEST(false);    // Not reached
    }
    common.interactive = false;
    common.on_error = outer;
    TEST(written_equals("PROG:20: error: RETURN without GOSUB\n"));
}


// msg_capture() appends to the given buffer, and msg_release() switches back
// to the output used before
static void test_capture(void)
{
    // 'written' is being captured by test_message(); capture again after
    // releasing it
    msg_release();
    ostream* out = common.msg.out;
    char_buffer mine;
    cbuf_init(&mine, 0);
    cbuf_putz(&mine, "> ");
    msg_capture(&mine);
    TEST(common.msg.out != out);
    msg_info("Captured");
    msg_release();
    TEST(common.msg.out == out);
    TEST(equals_zz(cbuf_getz(&mine), "> info: Captured\n"));
    cbuf_free(&mine);
    msg_capture(&written);
    TEST(written_equals(""));
}


// Tests of message.c
void test_message(void)
{
    cbuf_init(&written, 0);
    msg_capture(&written);

    test_report();
    test_column();
    test_interactive();
    test_prog_line();
    test_nested();
    test_warning_mode();
    test_shorthands();
    test_capture();

    msg_release();
    cbuf_free(&written);
}
