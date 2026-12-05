#include <common/cmdline.h>
#include <runtime.h>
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


// A program with options
static const cmdline_opt test_opts[] = {
    { "-o",          NULL,           "FILE", "Name of the result" },
    { "-save-temps", "--save-temps", NULL,   "Keep the files between" },
    { "--cc",        NULL,           "CMD",  "The C compiler" },
    { "--args",      NULL,           "[NAME]", "The arguments" },
};
static const cmdline_spec test_spec = {
    "[OPTION...] NAME", "Does something.\n", test_opts, elements(test_opts)
};


// Options are found in the table, with their arguments, also after '='
static void test_take(void)
{
    static const char* argv[] = {
        NULL, "-o", "x", "--save-temps", "--cc=gcc", "-save-temps", "--cc", "--",
        "--args", "--args=AB", "name",
    };
    set_args(elements(argv), argv);
    const char* arg = NULL;
    TEST(cmdline_option() && cmdline_take(&test_spec, &arg) == 0 && equals_zz(arg, "x"));
    TEST(cmdline_option() && cmdline_take(&test_spec, &arg) == 1 && !arg);
    TEST(cmdline_option() && cmdline_take(&test_spec, &arg) == 2 && equals_zz(arg, "gcc"));
    TEST(cmdline_option() && cmdline_take(&test_spec, &arg) == 1 && !arg);
    TEST(cmdline_option() && cmdline_take(&test_spec, &arg) == 2 && equals_zz(arg, "--"));
    // An argument that may be left out is only taken after '='
    TEST(cmdline_option() && cmdline_take(&test_spec, &arg) == 3 && !arg);
    TEST(cmdline_option() && cmdline_take(&test_spec, &arg) == 3 && equals_zz(arg, "AB"));
    TEST(!cmdline_option() && equals_zz(cmdline_shift(), "name"));
}


// The help lists the options, --help last
static void test_help(void)
{
    runtime.cmdline.ego = range_z("prog");
    char_buffer out;
    cbuf_init(&out, 0);
    cmdline_help(&out, &test_spec);
    TEST(equals_zz(cbuf_getz(&out),
        "Usage: prog [OPTION...] NAME\n"
        "Does something.\n"
        "\n"
        "Options:\n"
        "  -o FILE                     Name of the result\n"
        "  -save-temps, --save-temps   Keep the files between\n"
        "  --cc=CMD                    The C compiler\n"
        "  --args[=NAME]               The arguments\n"
        "  --help                      Write this help and stop\n"));
    cbuf_free(&out);
}


void test_cmdline(void)
{
    runtime_cmdline old = runtime.cmdline;
    test_simple();
    test_complex();
    test_rest();
    test_take();
    test_help();
    runtime.cmdline = old;
}

