#ifndef COMMON_PETSCII_H
#define COMMON_PETSCII_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include "cbuffer.h"
#include "init.h"
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>


// The PETSCII character set of the Commodore 64, and conversion of programs
// saved on a Commodore 64 to text, with control codes in strings written as
// {CLR} and so on, as described for the user in etc/petscii.txt




// Is 'data' a program saved on a Commodore 64, starting at $0801?
bool petscii_is_crunched(const char* data, size_t size);


// Convert a program saved on a Commodore 64, load address included, to text
// appended to 'buf'. 'path' is used in error messages
void petscii_decrunch(char_buffer* buf, const char* data, size_t size,
              const char* path);


// A line of a program for petscii_crunch(): its number, and its text after
// the number, as LIST shows it
typedef struct {
    size_t      number;
    const char* text;
} petscii_line;


// Convert the 'count' lines to a program as a Commodore 64 saves it, load
// address included, into 'buf': the inverse of petscii_decrunch(), which
// reads it back as the same text. Keywords become tokens, except in strings,
// after REM and in DATA, and control codes in braces, such as {CLR}, their
// codes. Characters are taken in the character set of upper case and
// graphics, as the C64 starts, and lower case letters, which are not in it,
// as in the set of lower and upper case, where they have the codes of upper
// case letters in the first, so they read back in upper case. Returns false
// if a character is in neither, with the number of its line in 'bad_line'
bool petscii_crunch(char_buffer* buf, const petscii_line* lines, size_t count,
                    size_t* bad_line);


// Unicode for a PETSCII code in the current character set. Control codes
// map to the control character with the same number
codepoint petscii_to_unicode(unsigned char code);


// Name of a control code, without braces, as written by petscii_decrunch(); NULL if
// it has none
const char* petscii_control_name(unsigned char code);


// Recognize a control code written in braces at 'text', which starts with
// '{'. Returns the length of the notation, braces included, and sets 'code'
// to the character it stands for, or returns 0 if it is not known
size_t petscii_control_parse(codepoint* code, char_range text);


#endif // COMMON_PETSCII_H
