#ifndef COMMON_PETSCII_H
#define COMMON_PETSCII_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include "cbuffer.h"
#include "filename.h"
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>


// Loading BASIC programs, and the PETSCII character set of the Commodore 64:
// programs saved on a Commodore 64 are converted to text, with control codes
// in strings written as {CLR} and so on, as described for the user in
// etc/petscii.txt


// Character set used when converting characters in strings
typedef enum {
    petscii_upper_graphics,     // Upper case and graphics, as at power-on
    petscii_lower_upper,        // Lower and upper case
} petscii_charset;


// Settings, in common.petscii
typedef struct {
    petscii_charset charset;
    bool            lower_names;    // Write {clr} rather than {CLR}
} petscii_settings;


// Read a BASIC program into 'buf', looking for it as open_program() does.
// A program saved on a Commodore 64 is converted to text; any other file is
// taken as text as it is. Returns false if no file was found. If 'path' is
// not NULL, it is set to the path of the file found, which stays valid
bool load_basic(char_buffer* buf, const file_spec* spec, char_range dir,
                const char** path);


// Is 'data' a program saved on a Commodore 64, starting at $0801?
bool is_crunched(const char* data, size_t size);


// Convert a program saved on a Commodore 64, load address included, to text
// appended to 'buf'. 'path' is used in error messages
void decrunch(char_buffer* buf, const char* data, size_t size,
              const char* path);


// Unicode for a PETSCII code in the current character set. Control codes
// map to the control character with the same number
codepoint petscii_to_unicode(unsigned char code);


// Name of a control code, without braces, as written by decrunch(); NULL if
// it has none
const char* control_name(unsigned char code);


// Recognize a control code written in braces at 'text', which starts with
// '{'. Returns the length of the notation, braces included, and sets 'code'
// to the character it stands for, or returns 0 if it is not known
size_t control_parse(codepoint* code, char_range text);


#endif // COMMON_PETSCII_H
