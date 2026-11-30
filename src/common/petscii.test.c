#include <common/cbuffer.h>
#include <common/filename.h>
#include <common/init.h>
#include <common/petscii.h>
#include <runtime.h>
#include <testing.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "test_common.h"


// Directory for files written by the tests; given by the build
#ifndef TEST_DIR
    #define TEST_DIR "out/test/"
#endif


// Test that 'text' is recognized as the control code 'code', all of it
static bool parses_as(const char* text, codepoint code)
{
    codepoint got = 0;
    size_t len = control_parse(&got, range_z(text));
    return len == strlen(text) && got == code;
}


// Test that 'text' is not recognized
static bool not_parsed(const char* text)
{
    codepoint got = 0;
    return control_parse(&got, range_z(text)) == 0;
}


// Names of control codes, as written
static void test_names(void)
{
    TEST(equals_zz(control_name(147), "CLR"));
    TEST(equals_zz(control_name(5), "WHT"));
    TEST(equals_zz(control_name(13), "RETURN"));
    TEST(equals_zz(control_name(0), "NULL"));
    TEST(equals_zz(control_name(1), "CTRL-A"));
    TEST(equals_zz(control_name(12), "CTRL-L"));
    TEST(equals_zz(control_name(26), "CTRL-Z"));
    TEST(control_name(0x80) == NULL);
    TEST(control_name(0x8F) == NULL);
    TEST(control_name('A') == NULL);

    // Every name written is recognized as the same code
    for (unsigned code = 0; code < 256; ++code) {
        const char* name = control_name((unsigned char)code);
        if (name) {
            char_buffer buf;
            cbuf_init(&buf, 0);
            cbuf_putc(&buf, '{');
            cbuf_putz(&buf, name);
            cbuf_putc(&buf, '}');
            TEST(parses_as(cbuf_getz(&buf), code));
            cbuf_free(&buf);
        }
    }
}


// Recognizing control codes in braces
static void test_parse(void)
{
    TEST(parses_as("{CLR}", 147));
    TEST(parses_as("{clr}", 147));
    TEST(parses_as("{Clr}", 147));
    TEST(parses_as("{CLEAR}", 147));
    TEST(parses_as("{rvs on}", 18));
    TEST(parses_as("{RVRS OFF}", 146));
    TEST(parses_as("{lt. red}", 150));
    TEST(parses_as("{\\n}", 13));
    TEST(parses_as("{\\r}", 13));
    TEST(parses_as("{\\f}", 12));
    TEST(parses_as("{CTRL-A}", 1));
    TEST(parses_as("{ctrl-z}", 26));
    TEST(parses_as("{ct b}", 2));
    TEST(parses_as("{SPACE}", ' '));
    TEST(parses_as("{null}", 0));

    // Only the notation is taken, not what follows
    codepoint code = 0;
    TEST(control_parse(&code, range_z("{DOWN}{DOWN}")) == 6 && code == 17);

    TEST(not_parsed("{FOO}"));
    TEST(not_parsed("{$82}"));      // Not yet
    TEST(not_parsed("{CLR"));
    TEST(not_parsed("CLR}"));
    TEST(not_parsed("{}"));
    TEST(not_parsed("{"));
    TEST(not_parsed(""));
    TEST(not_parsed("{CTRL-1}"));
    TEST(not_parsed("{CTRL-AB}"));
}


// PETSCII to Unicode in both character sets
static void test_unicode(void)
{
    petscii_charset saved = common.petscii.charset;

    common.petscii.charset = petscii_upper_graphics;
    TEST(petscii_to_unicode('A') == 'A');
    TEST(petscii_to_unicode('1') == '1');
    TEST(petscii_to_unicode(0x5C) == 0x00A3);     // Pound sign
    TEST(petscii_to_unicode(0x5E) == 0x2191);     // Up arrow
    TEST(petscii_to_unicode(0x5F) == 0x2190);     // Left arrow
    TEST(petscii_to_unicode(0x7E) == 0x03C0);     // Pi
    TEST(petscii_to_unicode(0xDE) == 0x03C0);
    TEST(petscii_to_unicode(0xFF) == 0x03C0);
    TEST(petscii_to_unicode(0x61) == 0x2660);     // Spade
    TEST(petscii_to_unicode(0xC1) == 0x2660);
    TEST(petscii_to_unicode(0xE1) == petscii_to_unicode(0xA1));
    TEST(petscii_to_unicode(0xFE) == petscii_to_unicode(0xBE));
    TEST(petscii_to_unicode(0x93) == 0x93);       // Control codes as they are
    TEST(petscii_to_unicode(0x05) == 0x05);

    common.petscii.charset = petscii_lower_upper;
    TEST(petscii_to_unicode('A') == 'a');
    TEST(petscii_to_unicode(0x61) == 'A');
    TEST(petscii_to_unicode(0xC1) == 'A');
    TEST(petscii_to_unicode(0xDA) == 'Z');
    TEST(petscii_to_unicode(0xBA) == 0x2713);     // Check mark
    TEST(petscii_to_unicode(0x93) == 0x93);

    common.petscii.charset = saved;
}


// A program saved on a Commodore 64:
//   10 PRINT"{CLR}HI"
//   20 REM PRINT
//   30 A=pi:IF A THEN 10
//   40 X=Y<byte 0xCC>
static const unsigned char program[] = {
    0x01, 0x08,
    0x10, 0x08, 10, 0, 0x99, '"', 0x93, 'H', 'I', '"', 0,
    0x18, 0x08, 20, 0, 0x8F, ' ', 0x99, 0,
    0x24, 0x08, 30, 0, 'A', 0xB2, 0xFF, ':', 0x8B, ' ', 'A', ' ', 0xA7, ' ',
                '1', '0', 0,
    0x2C, 0x08, 40, 0, 'X', 0xB2, 'Y', 0xCC, 0,
    0, 0,
};


// The program as text
static const char program_text[] =
    "10 PRINT\"{CLR}HI\"\n"
    "20 REM PRINT\n"
    "30 A=\xcf\x80:IF A THEN 10\n"
    "40 X=Y{$CC}\n";


// Test that decrunching 'size' bytes of 'program' gives 'expect'
static bool decrunches_to(size_t size, const char* expect)
{
    char_buffer buf;
    cbuf_init(&buf, 0);
    decrunch(&buf, (const char*)program, size, "test");
    bool equal = equals_zz(cbuf_getz(&buf), expect);
    cbuf_free(&buf);
    return equal;
}


// Converting programs to text
static void test_decrunch(void)
{
    TEST(is_crunched((const char*)program, sizeof(program)));
    TEST(!is_crunched("10 PRINT", 8));
    TEST(!is_crunched("\x01", 1));

    TEST(decrunches_to(sizeof(program), program_text));

    // A missing end is accepted
    TEST(decrunches_to(sizeof(program) - 2, program_text));
    TEST(decrunches_to(2, ""));

    // Settings: names in lower case; letters in strings in lower case, but
    // not outside them
    common.petscii.lower_names = true;
    common.petscii.charset = petscii_lower_upper;
    TEST(decrunches_to(13, "10 PRINT\"{clr}hi\"\n"));
    common.petscii.lower_names = false;
    common.petscii.charset = petscii_upper_graphics;
}


// Messages are written here while testing errors
static char_buffer written;


// A bad program gives an error, which goes on at common.on_error
static bool decrunch_fails(size_t size)
{
    static char_buffer buf;
    static bool failed;
    cbuf_init(&buf, 0);
    failed = false;
    if (setjmp(common.on_error) == 0) {
        decrunch(&buf, (const char*)program, size, "test");
    } else {
        failed = true;
    }
    cbuf_free(&buf);
    return failed && cbuf_len(&written) > 0;
}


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


// Load the file at 'path' with load_basic(), and test that it gives 'expect'
static bool loads_as(const char* path, const char* expect)
{
    file_spec spec;
    TEST(fspec_parse(&spec, range_z(path)) == fspec_ok);
    TEST(spec.kind == fname_native);
    char_buffer buf;
    cbuf_init(&buf, 0);
    const char* found = NULL;
    bool ok = load_basic(&buf, &spec, range_n("", 0), &found)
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
    const char* prg_path = test_file(&prg, "petscii.prg");
    const char* bas_path = test_file(&bas, "petscii.bas");

    // Saved on a Commodore 64
    write_file(prg_path, program, sizeof(program));
    TEST(loads_as(prg_path, program_text));

    // Text, taken as it is
    write_file(bas_path, "10 PRINT 1\r\n", 12);
    TEST(loads_as(bas_path, "10 PRINT 1\r\n"));
    write_file(bas_path, "", 0);
    TEST(loads_as(bas_path, ""));
    remove(bas_path);

    // Not found
    file_spec spec;
    fspec_parse(&spec, range_z(bas_path));
    char_buffer buf;
    cbuf_init(&buf, 0);
    TEST(!load_basic(&buf, &spec, range_n("", 0), NULL));
    cbuf_free(&buf);

    remove(prg_path);
    cbuf_free(&bas);
    cbuf_free(&prg);
}


// Errors
static void test_errors(void)
{
    ostream stream;
    ostream* saved = common.msg.out;
    cbuf_init(&written, 0);
    cbuf_ostream(&stream, &written);
    common.msg.out = &stream;
    common.interactive = true;

    // Cut off in a line, and in a line number
    TEST(decrunch_fails(10));
    cbuf_clear(&written);
    TEST(decrunch_fails(5));
    cbuf_clear(&written);

    // A .prg file that was not saved on a Commodore 64
    static char_buffer path;
    test_file(&path, "petscii-text.prg");
    write_file(cbuf_getz(&path), "10 PRINT 1\n", 11);
    static file_spec spec;
    fspec_parse(&spec, range_z(cbuf_getz(&path)));
    static char_buffer buf;
    cbuf_init(&buf, 0);
    if (setjmp(common.on_error) == 0) {
        load_basic(&buf, &spec, range_n("", 0), NULL);
        TEST(false);    // Not reached
    }
    TEST(cbuf_len(&written) > 0);
    remove(cbuf_getz(&path));
    cbuf_free(&buf);
    cbuf_free(&path);

    common.interactive = false;
    common.msg.out = saved;
    cbuf_free(&written);
}


// Tests of petscii.c
void test_petscii(void)
{
    test_names();
    test_parse();
    test_unicode();
    test_decrunch();
    test_load();
    test_errors();
}
