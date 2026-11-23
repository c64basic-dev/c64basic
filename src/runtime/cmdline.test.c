#include <runtime/chars.h>
#include <runtime/cmdline.h>
#include <runtime/init.h>
#include <runtime/util.h>
#include <testing.h>
#include "test_runtime.h"
#include <string.h>


static const char ego[] = "test_cmdline";


static void set_args(size_t argc, const char* argv[])
{
    runtime.cmdline.ego = range_z(ego);
    runtime.cmdline.argc = argc;
    runtime.cmdline.argv = (char**)argv;
    runtime.cmdline.shift = argc ? 1 : 0;
    runtime.cmdline.options = true;
}


void test_cmdline(void)
{
    runtime_cmdline old = runtime.cmdline;
    memset(&runtime.cmdline, 0, sizeof(runtime.cmdline));
    char_range default_ego = cmdline_ego();
    TEST(default_ego.len);
    TEST(default_ego.str[0]);

    static const char* argv1[] = {
        NULL,
    };
    set_args(elements(argv1), argv1);

    static const char* argv2[] = {
        NULL,
        "arg",
    };
    set_args(elements(argv2), argv2);
    TEST(equals_rz(cmdline_ego(), ego));

    static const char* argv3[] = {
        NULL,
        "--",
    };
    set_args(elements(argv3), argv3);
    TEST(equals_rz(cmdline_ego(), ego));

    runtime.cmdline = old;
}

