#ifndef RUNTIME_OSTREAM_H
#define RUNTIME_OSTREAM_H

#include <stdarg.h>
#include <stdint.h>
#include "chars.h"


// Used with "$L" specifier in oprint_va()
#define NO_LINE_NUMBER ((line_number)UINT64_MAX)
typedef uint64_t line_number;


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
void oputl(ostream* out, line_number line);


// Formatted output
//
// Specifier  Type         Output
// =========  ===========  ================================
//     $C     char         Single character (passed as int)
//     $Z     const char*  NUL-terminated string
//     $R     char_range   Sequence of characters
//     $I     int          Signed decimal number
//     $U     unsigned     Unsigned decimal number
//     $L     line_number  Line numbers that can be NO_LINE if undefined
//     $N     size_t       Unsigned decimal number
//     $$     (none)       Literal '$' - no argument
void oprint(ostream* out, const char* format, ...);
void oprint_va(ostream* out, const char* format, va_list va);


#endif // RUNTIME_OSTREAM_H
