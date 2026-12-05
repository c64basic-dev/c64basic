#include <common/cbuffer.h>
#include <common/init.h>
#include <common/message.h>
#include <common/petscii.h>
#include <runtime.h>
#include <testing.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "test_common.h"


// Test that 'text' is recognized as the control code 'code', all of it
static bool parses_as(const char* text, codepoint code)
{
    codepoint got = 0;
    size_t len = petscii_control_parse(&got, range_z(text));
    return len == strlen(text) && got == code;
}


// Test that 'text' is not recognized
static bool not_parsed(const char* text)
{
    codepoint got = 0;
    return petscii_control_parse(&got, range_z(text)) == 0;
}


// Names of control codes, as written
static void test_names(void)
{
    TEST(equals_zz(petscii_control_name(147), "CLR"));
    TEST(equals_zz(petscii_control_name(5), "WHT"));
    TEST(equals_zz(petscii_control_name(13), "RETURN"));
    TEST(equals_zz(petscii_control_name(0), "NULL"));
    TEST(equals_zz(petscii_control_name(1), "CTRL-A"));
    TEST(equals_zz(petscii_control_name(12), "CTRL-L"));
    TEST(equals_zz(petscii_control_name(26), "CTRL-Z"));
    TEST(petscii_control_name(0x80) == NULL);
    TEST(petscii_control_name(0x8F) == NULL);
    TEST(petscii_control_name('A') == NULL);

    // Every name written is recognized as the same code
    for (unsigned code = 0; code < 256; ++code) {
        const char* name = petscii_control_name((unsigned char)code);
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
    TEST(petscii_control_parse(&code, range_z("{DOWN}{DOWN}")) == 6 && code == 17);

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
static const unsigned char prog[] = {
    0x01, 0x08,
    0x10, 0x08, 10, 0, 0x99, '"', 0x93, 'H', 'I', '"', 0,
    0x18, 0x08, 20, 0, 0x8F, ' ', 0x99, 0,
    0x24, 0x08, 30, 0, 'A', 0xB2, 0xFF, ':', 0x8B, ' ', 'A', ' ', 0xA7, ' ',
                '1', '0', 0,
    0x2C, 0x08, 40, 0, 'X', 0xB2, 'Y', 0xCC, 0,
    0, 0,
};


// The program as text
static const char prog_text[] =
    "10 PRINT\"{CLR}HI\"\n"
    "20 REM PRINT\n"
    "30 A=\xcf\x80:IF A THEN 10\n"
    "40 X=Y{$CC}\n";


// Test that decrunching 'size' bytes of 'prog' gives 'expect'
static bool decrunches_to(size_t size, const char* expect)
{
    char_buffer buf;
    cbuf_init(&buf, 0);
    petscii_decrunch(&buf, (const char*)prog, size, "test");
    bool equal = equals_zz(cbuf_getz(&buf), expect);
    cbuf_free(&buf);
    return equal;
}


// Converting programs to text
static void test_decrunch(void)
{
    TEST(petscii_is_crunched((const char*)prog, sizeof(prog)));
    TEST(!petscii_is_crunched("10 PRINT", 8));
    TEST(!petscii_is_crunched("\x01", 1));

    TEST(decrunches_to(sizeof(prog), prog_text));

    // A missing end is accepted
    TEST(decrunches_to(sizeof(prog) - 2, prog_text));
    TEST(decrunches_to(2, ""));

    // Settings: names in lower case; letters in strings in lower case, but
    // not outside them
    common.petscii.lower_names = true;
    common.petscii.charset = petscii_lower_upper;
    TEST(decrunches_to(13, "10 PRINT\"{clr}hi\"\n"));
    common.petscii.lower_names = false;
    common.petscii.charset = petscii_upper_graphics;
}


// Whether crunching 'lines' gives exactly the 'size' bytes of 'expect'
static bool crunches_to(const petscii_line* lines, size_t count, const void* expect, size_t size)
{
    char_buffer buf;
    cbuf_init(&buf, 0);
    size_t bad = 0;
    bool ok = petscii_crunch(&buf, lines, count, &bad)
              && cbuf_len(&buf) == size && memcmp(cbuf_getr(&buf).str, expect, size) == 0;
    cbuf_free(&buf);
    return ok;
}


// Converting text to programs: the inverse of decrunching
static void test_crunch(void)
{
    static const petscii_line lines[] = {
        { 10, "PRINT\"{CLR}HI\"" },
        { 20, "REM PRINT" },
        { 30, "A=\xcf\x80:IF A THEN 10" },
        { 40, "X=Y{$CC}" },
    };
    // Decrunched again, it is the same text; REM PRINT stays text, as on the
    // C64, where prog has a token for it
    char_buffer buf;
    cbuf_init(&buf, 0);
    size_t bad = 0;
    TEST(petscii_crunch(&buf, lines, 4, &bad));
    char_buffer text;
    cbuf_init(&text, 0);
    petscii_decrunch(&text, cbuf_getr(&buf).str, cbuf_len(&buf), "test");
    TEST(equals_zz(cbuf_getz(&text), prog_text));
    cbuf_free(&text);
    TEST(cbuf_len(&buf) == sizeof(prog) + 4);
    // ? is PRINT; in DATA nothing is a token until ':'
    static const petscii_line short_forms[] = { { 1, "?TO:DATA TO,\"A:B\":TO" } };
    static const unsigned char short_prog[] = {
        0x01, 0x08, 0x15, 0x08, 1, 0, 0x99, 0xA4, ':', 0x83, ' ', 'T', 'O', ',',
        '"', 'A', ':', 'B', '"', ':', 0xA4, 0, 0, 0,
    };
    TEST(crunches_to(short_forms, 1, short_prog, sizeof(short_prog)));
    // Lower case letters have the codes of upper case letters
    static const petscii_line lower[] = { { 10, "PRINT\"{clr}hi\"" } };
    static const unsigned char lower_prog[] = {
        0x01, 0x08, 0x0C, 0x08, 10, 0, 0x99, '"', 0x93, 'H', 'I', '"', 0, 0, 0,
    };
    TEST(crunches_to(lower, 1, lower_prog, sizeof(lower_prog)));
    // A character in neither
    static const petscii_line euro[] = { { 10, "PRINT" }, { 20, "PRINT\"\xe2\x82\xac\"" } };
    TEST(!petscii_crunch(&buf, euro, 2, &bad) && bad == 20);
    cbuf_free(&buf);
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
    if (setjmp(*common.on_error) == 0) {
        petscii_decrunch(&buf, (const char*)prog, size, "test");
    } else {
        failed = true;
    }
    cbuf_free(&buf);
    return failed && cbuf_len(&written) > 0;
}


// Errors in programs saved on a Commodore 64
static void test_errors(void)
{
    cbuf_init(&written, 0);
    msg_capture(&written);
    jmp_buf here;
    jmp_buf* outer = common.on_error;
    common.on_error = &here;
    common.interactive = true;

    // Cut off in a line, and in a line number
    TEST(decrunch_fails(10));
    cbuf_clear(&written);
    TEST(decrunch_fails(5));

    common.interactive = false;
    common.on_error = outer;
    msg_release();
    cbuf_free(&written);
}


// Tests of petscii.c
void test_petscii(void)
{
    test_names();
    test_parse();
    test_unicode();
    test_decrunch();
    test_crunch();
    test_errors();
}
