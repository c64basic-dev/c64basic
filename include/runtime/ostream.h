#ifndef RUNTIME_OSTREAM_H
#define RUNTIME_OSTREAM_H

#include <stdarg.h>
#include <stdint.h>
#include "chars.h"


// Magic undefined line number 
#define NO_LINE_NUMBER ((line_number)UINT64_MAX)


// Types in BASIC programs - TODO: move somewhere else
typedef uint64_t  line_number;    // $L specifier in oprint_va()
typedef int64_t   integer;        // $I specifier in oprint_va()
typedef double    floating;       // $F specifier in oprint_va()


// Basic output operation
typedef void put_fn(void* user, char ch);


// Abstract output stream
typedef struct {
    put_fn*  put;
    void*    user;
} ostream;


// Not so abstract standard devices
extern ostream std_output;
extern ostream std_error;


// Output single values
void oputc(ostream* out, char ch);
void oputz(ostream* out, const char* str);
void oputr(ostream* out, char_range range);
void oputi(ostream* out, int64_t num);
void oputu(ostream* out, uint64_t num);
void oputf(ostream* out, floating num);
void oputl(ostream* out, line_number line);


// Formatted output
//
// Specifier  Type         Output
// =========  ===========  ================================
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
void oprint(ostream* out, const char* format, ...);
void oprint_va(ostream* out, const char* format, va_list va);


#endif // RUNTIME_OSTREAM_H
