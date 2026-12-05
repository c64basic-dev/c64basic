#include <runtime/ostream.h>
#include <runtime/print.h>
#include <runtime/screen.h>
#include <runtime/types.h>
#include <runtime/util.h>
#include <stddef.h>


// A number as PRINT writes it
RT_STATIC void print_number(ostream* out, floating num)
{
    if (!(num < 0)) {
        oputc(out, ' ');
    }
    oputf(out, num);
    oputc(out, ' ');
}


// End a line
RT_STATIC void print_newline(ostream* out)
{
    oputc(out, out->newline);
}


// End the output of a program
RT_STATIC void print_finish(ostream* out)
{
    if (out->column != 0) {
        oputc(out, '\n');
    }
    if (out->screen) {
        screen_finish(out);
    }
}


// The comma of PRINT
RT_STATIC void print_comma(ostream* out)
{
    print_tab(out, (out->column / 10 + 1) * 10);
}


// Move 'count' columns right: spaces, or in screen mode, cursor right, which
// leaves what is on the screen, as on the C64
static void print_right(ostream* out, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        if (out->screen == OSTREAM_FULL) {
            screen_control(out, 29);
        } else {
            oputc(out, ' ');
        }
    }
}


// TAB( of PRINT
RT_STATIC void print_tab(ostream* out, size_t column)
{
    if (out->column < column) {
        print_right(out, column - out->column);
    }
}


// SPC( of PRINT
RT_STATIC void print_spc(ostream* out, size_t count)
{
    print_right(out, count);
}
