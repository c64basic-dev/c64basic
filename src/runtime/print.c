#include <runtime/ostream.h>
#include <runtime/print.h>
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
}


// The comma of PRINT
RT_STATIC void print_comma(ostream* out)
{
    print_tab(out, (out->column / 10 + 1) * 10);
}


// TAB( of PRINT
RT_STATIC void print_tab(ostream* out, size_t column)
{
    while (out->column < column) {
        oputc(out, ' ');
    }
}


// SPC( of PRINT
RT_STATIC void print_spc(ostream* out, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        oputc(out, ' ');
    }
}
