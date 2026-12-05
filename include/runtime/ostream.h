#ifndef RUNTIME_OSTREAM_H
#define RUNTIME_OSTREAM_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include "chars.h"
#include "types.h"
#include "util.h"


// Basic output operation
typedef void put_fn(void* user, char ch);


// Abstract output stream. 'column' is the position on the current line,
// counted in code points from 0 and kept up to date by the functions below:
// PRINT uses it for comma zones, TAB() and SPC(), and POS() returns it.
// 'newline' is the byte PRINT ends a line with: '\n', or '\r' for a file
// of the C64, which a CHR$(10) written to it must not be taken for.
// 'screen' is OSTREAM_SCREEN for the screen, which carries out the control
// codes of the C64, or OSTREAM_FULL when it is in screen mode, where it
// takes every character (runtime/screen.h); 'held' is the first byte of one
// of the codes from 128 to 159, U+0080 to U+009F, until the second shows
// which it is
// PERF: every character is an indirect call of 'put'. A buffer in the stream,
//       written in blocks, would make oputc() a compare and a store, but
//       needs rules for when to write it (when full, at a newline, before
//       input, before writing to std_error and at exit), which are easy to
//       get wrong
typedef struct {
    put_fn*  put;
    void*    user;
    size_t   column;
    char     newline;
    unsigned char screen;
    unsigned char held;
} ostream;


// What ostream.screen says the stream is
#define OSTREAM_PLAIN   0   // Any stream but the screen
#define OSTREAM_SCREEN  1   // The screen, in line mode
#define OSTREAM_FULL    2   // The screen, in screen mode


// Not so abstract standard devices
RT_EXTERN ostream std_output;
RT_EXTERN ostream std_error;


// Set up a stream writing through 'put', at column 0, with '\n' as new line
RT_EXTERN void ostream_init(ostream* out, put_fn* put, void* user);


// Output single values
RT_EXTERN void oputa(ostream* out, location loc);
RT_EXTERN void oputb(ostream* out, bstring str);
RT_EXTERN void oputc(ostream* out, char ch);
RT_EXTERN void oputf(ostream* out, floating num);
RT_EXTERN void oputi(ostream* out, int64_t num);
RT_EXTERN void oputl(ostream* out, line_number line);
RT_EXTERN void oputr(ostream* out, char_range range);
RT_EXTERN void oputu(ostream* out, uint64_t num);
RT_EXTERN void oputz(ostream* out, const char* str);


// Formatted output
//
// Specifier  Type         Output
// =========  ===========  ================================
//     $A     location     File and line, or "LINE " and line
//     $B     bstring      BASIC string
//     $C     char         Single character (passed as int)
//     $Z     const char*  NUL-terminated string
//     $R     char_range   Sequence of characters
//     $I     integer      Signed decimal number
//     $F     floating     Decimal number as BASIC prints it
//     $L     line_number  Line number, or text if NO_LINE_NUMBER
//     $N     size_t       Unsigned decimal number
//     $$     (none)       Literal '$' - no argument
//
// Arguments must have exactly the type given, e.g. (integer)42 for $I
RT_EXTERN void oprint(ostream* out, const char* format, ...);
RT_EXTERN void oprint_va(ostream* out, const char* format, va_list va);


#endif // RUNTIME_OSTREAM_H
