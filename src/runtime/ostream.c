#include <runtime/bstring.h>
#include <runtime/chars.h>
#include <runtime/error.h>
#include <runtime/ostream.h>
#include <runtime/screen.h>
#include <runtime/util.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>


// Implements standard output as generic output device
static void putc_on_stdout(void* user, char ch)
{
    unused(user);
    putchar((unsigned char)ch);
}


// Implements standard error as generic output device
static void putc_on_stderr(void* user, char ch)
{
    unused(user);
    fputc((unsigned char)ch, stderr);
}


// Standard devices
RT_STATIC ostream std_output = { putc_on_stdout, NULL, 0, '\n', OSTREAM_SCREEN, 0 };
RT_STATIC ostream std_error  = { putc_on_stderr, NULL, 0, '\n', OSTREAM_PLAIN, 0 };


// Set up a stream writing through 'put', at column 0
RT_STATIC void ostream_init(ostream* out, put_fn* put, void* user)
{
    out->put    = put;
    out->user   = user;
    out->column = 0;
    out->newline = '\n';
    out->screen = OSTREAM_PLAIN;
    out->held   = 0;
}


// The first byte of the UTF-8 of U+0080 to U+00BF, which holds the control
// codes of the C64 from 128 to 159
#define C1_LEAD 0xC2u


// A byte to the screen that is, or may be part of, a control code: one from
// 0 to 31, or the two bytes of one from 128 to 159, which is carried out
static void emit_on_screen(ostream* out, unsigned char byte)
{
    if (out->held) {
        out->held = 0;
        if (byte >= 0x80u && byte <= 0x9Fu) {
            screen_control(out, byte);
            return;
        }
        out->put(out->user, (char)C1_LEAD);
        ++out->column;
        out->put(out->user, (char)byte);
    } else if (byte == C1_LEAD) {
        out->held = 1;
    } else {
        screen_control(out, byte);
    }
}


// Write one byte and keep the column up to date: a newline goes back to
// column 0, and every printable ASCII character or first byte of a UTF-8
// sequence moves one column on. Other control characters do not move it.
// To the screen, the control codes of the C64 are carried out instead, and
// in screen mode, the screen takes every byte
static void emit(ostream* out, char ch)
{
    unsigned char byte = (unsigned char)ch;
    if (out->screen) {
        if (out->screen == OSTREAM_FULL) {
            screen_byte(out, byte);
            return;
        }
        if (byte < 0x20u || byte == C1_LEAD || out->held) {
            emit_on_screen(out, byte);
            return;
        }
    }
    out->put(out->user, ch);
    if (ch == '\n' || ch == '\r') {
        out->column = 0;
    } else if (byte >= 0x20u && byte != 0x7Fu && (byte & 0xC0u) != 0x80u) {
        ++out->column;
    }
}


// Single character
RT_STATIC void oputc(ostream* out, char ch)
{
    emit(out, ch);
}


// Null-terminated string
RT_STATIC void oputz(ostream* out, const char* str)
{
    while (*str) {
        emit(out, *str++);
    }
}


// Sequence of characters, not null-terminated
RT_STATIC void oputr(ostream* out, char_range range)
{
    const char* str = range.str;
    const char* end = str + range.len;
    while (str < end) {
        emit(out, *str++);
    }
}


// Output signed integer
RT_STATIC void oputi(ostream* out, int64_t num)
{
    digit_buffer buf;
    oputz(out, int_to_dec(&buf, num));
}


// Output unsigned integer
RT_STATIC void oputu(ostream* out, uint64_t num)
{
    digit_buffer buf;
    oputz(out, uint_to_dec(&buf, num));
}


// Output floating point number as BASIC prints it
RT_STATIC void oputf(ostream* out, floating num)
{
    digit_buffer buf;
    oputz(out, float_to_dec(&buf, num));
}


// Line numbers are special to handle the 'line_number' type
RT_STATIC void oputl(ostream* out, line_number line)
{
    if (line == NO_LINE_NUMBER) {
        oputz(out, "(no line number)");
    } else {
        oputu(out, line);
    }
}


// Location in a BASIC program: file and line, or "LINE " and the line
RT_STATIC void oputa(ostream* out, location at)
{
    if (at.file) {
        oputz(out, at.file);
        oputz(out, ":");
    } else {
        oputz(out, "LINE ");
    }
    oputl(out, at.line);
}


// BASIC string
RT_STATIC void oputb(ostream* out, bstring str)
{
    oputr(out, bstr_getr(str));
}


// Formatted output - NOT same format string as printf()
RT_STATIC void oprint(ostream* out, const char* format, ...)
{
    va_list va;
    va_start(va, format);
    oprint_va(out, format, va);
    va_end(va);
}


// Formatted output - NOT same format string as printf()
RT_STATIC void oprint_va(ostream* out, const char* format, va_list va)
{
    while (*format) {
        char ch = *format++;
        if (ch != '$') {
            emit(out, ch);
        } else {
            ch = *format++;
            switch (ch) {
                case 'A':
                    oputa(out, va_arg(va, location));
                    break;
                case 'B':
                    oputb(out, va_arg(va, bstring));
                    break;
                case 'C':
                    ch = (char)va_arg(va, int);
                    oputc(out, ch);
                    break;
                case 'Z':
                    oputz(out, va_arg(va, const char*));
                    break;
                case 'R':
                    oputr(out, va_arg(va, char_range));
                    break;
                case 'I':
                    oputi(out, va_arg(va, integer));
                    break;
                case 'L':
                    oputl(out, va_arg(va, line_number));
                    break;
                case 'F':
                    oputf(out, va_arg(va, floating));
                    break;
                case 'N':
                    oputu(out, va_arg(va, size_t));
                    break;
                case '$':
                    oputc(out, ch);
                    break;
                default:
                    panic("Internal error. Bad format passed to oprint_va()");
                    break;
            }
        }
    }
}
