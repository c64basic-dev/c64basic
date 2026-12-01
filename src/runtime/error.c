#include <runtime/chars.h>
#include <runtime/cmdline.h>
#include <runtime/error.h>
#include <runtime/ostream.h>
#include <runtime/util.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>


// Terminate due to fatal error
RT_STATIC void die(void)
{
    exit(EXIT_FAILURE);
}


// Emit "program: " message prefix
static void msg_prefix(void)
{
    char_range ego = cmdline_ego();
    oputr(&std_error, ego);
    oputz(&std_error, ": ");
}


// End message using strerror(error) if (error != 0)
static void msg_suffix(int error)
{
    if (error) {
        oputz(&std_error, ": ");
        oputz(&std_error, strerror(error));
    }
    oputc(&std_error, '\n');
}


// Terminate with error message
RT_STATIC void panic(const char* format, ...)
{
    va_list va;
    msg_prefix();
    va_start(va, format);
    oprint_va(&std_error, format, va);
    va_end(va);
    msg_suffix(0);
    die();
}
