#include <common/cbuffer.h>
#include <common/process.h>
#include <runtime.h>
#include <testing.h>
#include <stdbool.h>
#include <stdio.h>
#include "test_common.h"


// Whether 'arg' is quoted as 'expect'
static bool quoted(const char* arg, const char* expect)
{
    char_buffer out;
    cbuf_init(&out, 0);
    process_quote(&out, arg);
    bool same = equals_zz(cbuf_getz(&out), expect);
    if (!same) {
        fprintf(stderr, "expected: %s\ngot:      %s\n", expect, cbuf_getz(&out));
    }
    cbuf_free(&out);
    return same;
}


// Quoting
static void test_quote(void)
{
#ifdef _WIN32
    TEST(quoted("", "\"\""));
    TEST(quoted("a b", "\"a b\""));
    TEST(quoted("C:\\dir\\", "\"C:\\dir\\\\\""));
    TEST(quoted("say \"hi\"", "\"say \\\"hi\\\"\""));
    TEST(quoted("a\\\"b", "\"a\\\\\\\"b\""));
#else
    TEST(quoted("", "''"));
    TEST(quoted("a b", "'a b'"));
    TEST(quoted("it's $HOME", "'it'\\''s $HOME'"));
    TEST(quoted("a\\b\"c", "'a\\b\"c'"));
#endif
}


// Running programs and getting their exit status
static void test_run(void)
{
#ifndef _WIN32
    const char* ok[] = { "sh", "-c", "exit 0", NULL };
    const char* three[] = { "sh", "-c", "exit 3", NULL };
    const char* quote[] = { "sh", "-c", "test \"$0\" = \"it's a b\"", "it's a b", NULL };
    TEST(process_run(ok) == 0);
    TEST(process_run(three) == 3);
    TEST(process_run(quote) == 0);
#endif
}


// Tests of process.c
void test_process(void)
{
    test_quote();
    test_run();
}
