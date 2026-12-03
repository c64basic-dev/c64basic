#include <runtime/ostream.h>
#include <runtime/print.h>
#include <runtime/types.h>
#include <runtime/util.h>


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
    oputc(out, '\n');
}


// End the output of a program
RT_STATIC void print_finish(ostream* out)
{
    if (out->column != 0) {
        oputc(out, '\n');
    }
}
