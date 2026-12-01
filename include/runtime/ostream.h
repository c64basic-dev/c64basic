#ifndef RUNTIME_OSTREAM_H
#define RUNTIME_OSTREAM_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include <stdarg.h>
#include <stdint.h>
#include "chars.h"
#include "types.h"
#include "util.h"


// Basic output operation
typedef void put_fn(void* user, char ch);


// Abstract output stream
typedef struct {
    put_fn*  put;
    void*    user;
} ostream;


// Not so abstract standard devices
RT_EXTERN ostream std_output;
RT_EXTERN ostream std_error;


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
// TODO: $A at_location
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
