#ifndef RUNTIME_INPUT_H
#define RUNTIME_INPUT_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "bstring.h"
#include "istream.h"
#include "types.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>


// What INPUT and INPUT# read, lines, and how they take them apart, and what
// GET and GET# read, single keys, from an istream.
// TODO: letters are taken as typed, so "y" stays "y". On the C64 a key
//       without SHIFT gives a capital in the mode it starts in, so programs
//       test eg. A$="Y"; come back to whether a-z should become A-Z, perhaps
//       by an option
// As on the C64, a line holds fields separated by ',': spaces before
// a field are skipped, a field in quotes may hold ',' and ':', and any other
// field ends at ',' or ':'. A ':' ends what INPUT takes from the line. A
// line that is empty, or has only spaces, holds one empty field


// Why a field cannot be read, for "?Redo from start"
typedef enum {
    input_not_number,       // 'bad' is the field, which is not a number
    input_quoted_number,    // A number in quotes
    input_after_quote,      // 'bad' is the text after the closing quote
} input_problem;


// The line being taken apart, in runtime_globals
typedef struct {
    char*   text;   // The line, without its end and spaces at the end
    size_t  len;
    size_t  cap;
    size_t  pos;    // Where the next field begins
    bool    fresh;  // No field has been taken from the line yet
    bool    done;   // The last field ended the line, at its end or at ':'
    bool    extra;  // ... and there was more after it: a ':' or a ','
    size_t  end;    // Where the last field ended: at ',', ':' or the end
    input_problem   problem;    // Why the last field could not be read
    char_range      bad;        // ... and the text that tells
} input_state;


// What taking a field gives
typedef enum {
    input_ok,       // The field, in the value
    input_more,     // The line has no more fields, so a new line is needed
    input_redo,     // The field cannot be read, so INPUT must start again
} input_result;


// Read a line from 'in', without its end. From a keyboard, a line ends at
// LF, CR, or CR LF, and the spaces at its end are not taken, as the screen
// editor of the C64 never takes them; from any other stream it ends at CR,
// as on the C64. Returns false at the end of the input, if there was
// nothing before it; a terminal may have more after that
RT_EXTERN bool input_read(istream* in);


// The next key from 'in' for GET, in 'key': a string of one character, or ""
// if no key has come, as GET never waits, as on the C64. From a keyboard,
// RETURN is CHR$(13), and so is the end of a line, LF or CR LF, and the key
// that deletes backwards (127 or 8) is CHR$(20), the DEL of the C64; any
// other stream gives its characters as they are. Returns false at the end of the
// input, with "" as the key
// TODO: the cursor keys and function keys, which a terminal sends as
//       several characters, once the screen is in place
RT_EXTERN bool input_key(istream* in, bstring* key);


// The next field for a string: the text between the quotes, or all of it,
// spaces after it included. Text after the closing quote, other than spaces
// before ',' or ':', is input_redo
RT_EXTERN input_result input_string(bstring* value);


// The next field for a number, read as VAL reads it, spaces ignored; an
// empty field is 0. Anything else in it, quotes included, is input_redo. A
// number too large gives infinity, which the caller turns into an error
RT_EXTERN input_result input_number(floating* value);


// Whether the line goes on after the last field taken: INPUT then writes
// "?Extra ignored" and 'rest', which is all from the ',' or ':' after it
RT_EXTERN bool input_extra(char_range* rest);


#endif // RUNTIME_INPUT_H
