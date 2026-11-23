#include <common/cmdline.h>
#include <runtime/chars.h>
#include <runtime/cmdline.h>
#include <runtime/init.h>
#include <runtime/util.h>
#include <testing.h>
#include <stddef.h>
#include <string.h>
#include "test_common.h"


static const char_range empty_range = { NULL, 0 };


static void set_args(size_t argc, const char* argv[])
{
    runtime.cmdline.ego = empty_range;
    runtime.cmdline.argc = argc;
    runtime.cmdline.argv = (char**)argv;
    runtime.cmdline.shift = argc ? 1 : 0;
    runtime.cmdline.options = true;
}


static void test_rest(void)
{
    size_t n;

    char_buffer buf;
    cbuf_init(&buf, 0);

    static const char* argv1[] = {
        NULL,
    };
    set_args(elements(argv1), argv1);
    n = cmdline_rest(&buf);
    TEST(n == 0);

    static const char* argv2[] = {
        NULL,
        "-not_option",
    };
    set_args(elements(argv2), argv2);
    n = cmdline_rest(&buf);
    TEST(n == 1);
    TEST(equals_zz(cbuf_getz(&buf), "-not_option"));

    static const char* argv3[] = {
        NULL,
        "-arg1",
        "",
        "arg3",
        "arg4",
    };
    set_args(elements(argv3), argv3);
    n = cmdline_rest(&buf);
    TEST(n == 3);
    TEST(equals_zz(cbuf_getz(&buf), "-arg1 arg3 arg4"));

    cbuf_free(&buf);
}


static void test_simple(void)
{
    memset(&runtime.cmdline, 0, sizeof(runtime.cmdline));
    char_range default_ego = cmdline_ego();
    TEST(default_ego.len);
    TEST(default_ego.str[0]);

    static const char* argv1[] = {
        NULL,
    };
    set_args(elements(argv1), argv1);
    TEST(!cmdline_more());
    TEST(!cmdline_option());
    TEST(cmdline_shift() == NULL);

    static const char* argv2[] = {
        NULL,
        "arg",
    };
    set_args(elements(argv2), argv2);
    TEST(!cmdline_option());
    TEST(equals_zz(cmdline_shift(), "arg"));
    TEST(!cmdline_more());
    TEST(!cmdline_option());
    TEST(cmdline_shift() == NULL);

    static const char* argv3[] = {
        NULL,
        "--",
    };
    set_args(elements(argv3), argv3);
    TEST(!cmdline_more());
    TEST(!cmdline_option());
    TEST(cmdline_shift() == NULL);
}


static void test_complex(void)
{
    static const char* argv[] = {
        NULL,
        "arg1",
        "-arg2",
        "arg3",
        "-",
        "--arg5",
        "--",
        "-arg7",
        "arg8",
    };

    set_args(elements(argv), argv);

    TEST(!cmdline_option());
    TEST(cmdline_more());
    TEST(equals_zz(cmdline_shift(), "arg1"));

    TEST(cmdline_option());
    TEST(cmdline_more());
    TEST(equals_zz(cmdline_shift(), "-arg2"));

    TEST(!cmdline_option());
    TEST(cmdline_more());
    TEST(equals_zz(cmdline_shift(), "arg3"));

    TEST(!cmdline_option());
    TEST(cmdline_more());
    TEST(equals_zz(cmdline_shift(), "-"));

    TEST(cmdline_option());
    TEST(cmdline_more());
    TEST(equals_zz(cmdline_shift(), "--arg5"));

    TEST(!cmdline_option());
    TEST(cmdline_more());
    TEST(equals_zz(cmdline_shift(), "-arg7"));

    TEST(!cmdline_option());
    TEST(cmdline_more());
    TEST(equals_zz(cmdline_shift(), "arg8"));

    TEST(cmdline_shift() == NULL);
    TEST(!cmdline_option());
    TEST(!cmdline_more());
}


void test_cmdline(void)
{
    runtime_cmdline old = runtime.cmdline;
    test_simple();
    test_complex();
    test_rest();
    runtime.cmdline = old;
}

