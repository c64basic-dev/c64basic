#include <common/cbuffer.h>
#include <common/filename.h>
#include <common/init.h>
#include <common/message.h>
#include <common/program.h>
#include <runtime.h>
#include <testing.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include "test_common.h"


// Directory for files written by the tests; given by the build
#ifndef TEST_DIR
    #define TEST_DIR "out/test/"
#endif


// A program saved on a Commodore 64:
//   10 PRINT"{CLR}HI"
//   20 END
static const unsigned char program[] = {
    0x01, 0x08,
    0x10, 0x08, 10, 0, 0x99, '"', 0x93, 'H', 'I', '"', 0,
    0x16, 0x08, 20, 0, 0x80, 0,
    0, 0,
};


// The program as text
static const char program_text[] =
    "10 PRINT\"{CLR}HI\"\n"
    "20 END\n";


// Path of the test file 'name' in TEST_DIR
static const char* test_file(char_buffer* buf, const char* name)
{
    cbuf_init(buf, 0);
    cbuf_putz(buf, TEST_DIR);
    cbuf_putz(buf, name);
    return cbuf_getz(buf);
}


// Write 'size' bytes to a file at 'path'
static void write_file(const char* path, const void* data, size_t size)
{
    FILE* fp = fopen(path, "wb");
    TEST(fp != NULL);
    TEST(fwrite(data, 1, size, fp) == size);
    fclose(fp);
}


// Load the file at 'path' with program_load(), and test that it gives
// 'expect'
static bool loads_as(const char* path, const char* expect)
{
    file_spec spec;
    TEST(fspec_parse(&spec, range_z(path)) == fspec_ok);
    TEST(spec.kind == fspec_native);
    char_buffer buf;
    cbuf_init(&buf, 0);
    const char* found = NULL;
    bool ok = program_load(&buf, &spec, range_n("", 0), &found)
           && equals_zz(found, path)
           && equals_zz(cbuf_getz(&buf), expect);
    cbuf_free(&buf);
    return ok;
}


// Loading programs
static void test_load(void)
{
    char_buffer prg;
    char_buffer bas;
    const char* prg_path = test_file(&prg, "program.prg");
    const char* bas_path = test_file(&bas, "program.bas");

    // Saved on a Commodore 64
    write_file(prg_path, program, sizeof(program));
    TEST(loads_as(prg_path, program_text));

    // Text, taken as it is
    write_file(bas_path, "10 PRINT 1\r\n", 12);
    TEST(loads_as(bas_path, "10 PRINT 1\r\n"));
    write_file(bas_path, "", 0);
    TEST(loads_as(bas_path, ""));

    // Appended to what is in the buffer already
    file_spec spec;
    TEST(fspec_parse(&spec, range_z(prg_path)) == fspec_ok);
    char_buffer buf;
    cbuf_init(&buf, 0);
    cbuf_putz(&buf, "5 REM\n");
    TEST(program_load(&buf, &spec, range_n("", 0), NULL));
    TEST(equals_zz(cbuf_getz(&buf), "5 REM\n10 PRINT\"{CLR}HI\"\n20 END\n"));
    cbuf_free(&buf);

    // Not found
    remove(bas_path);
    TEST(fspec_parse(&spec, range_z(bas_path)) == fspec_ok);
    cbuf_init(&buf, 0);
    TEST(!program_load(&buf, &spec, range_n("", 0), NULL));
    TEST(cbuf_len(&buf) == 0);
    cbuf_free(&buf);

    remove(prg_path);
    cbuf_free(&bas);
    cbuf_free(&prg);
}


// A .prg file that was not saved on a Commodore 64 is an error, which goes on
// at common.on_error when interactive
static void test_errors(void)
{
    char_buffer written;
    cbuf_init(&written, 0);
    msg_capture(&written);
    jmp_buf here;
    jmp_buf* outer = common.on_error;
    common.on_error = &here;
    common.interactive = true;

    // Static, as locals changed after setjmp() are indeterminate after
    // longjmp()
    static char_buffer path;
    static char_buffer buf;
    static file_spec spec;
    test_file(&path, "program-text.prg");
    write_file(cbuf_getz(&path), "10 PRINT 1\n", 11);
    TEST(fspec_parse(&spec, range_z(cbuf_getz(&path))) == fspec_ok);
    cbuf_init(&buf, 0);
    if (setjmp(here) == 0) {
        program_load(&buf, &spec, range_n("", 0), NULL);
        TEST(false);    // Not reached
    }
    TEST(cbuf_len(&written) > 0);
    remove(cbuf_getz(&path));
    cbuf_free(&buf);
    cbuf_free(&path);

    common.interactive = false;
    common.on_error = outer;
    msg_release();
    cbuf_free(&written);
}


// Tests of program.c
void test_program(void)
{
    test_load();
    test_errors();
}
