#ifndef RUNTIME_INPUT_H
#define RUNTIME_INPUT_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "bstring.h"
#include "types.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>


// The keyboard, which is standard input: lines typed, as INPUT takes them
// apart, and single keys, as GET takes them.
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


// The keyboard, in runtime_globals: the line being taken apart, and where
// the keys come from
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
    FILE*   source;     // Where keys come from, standard input unless set
    int     terminal;   // 1 if it is a terminal, 0 if not, -1 if not known
    unsigned char ahead[4096];  // Bytes read from it, but not yet taken
    size_t  ahead_len;
    size_t  ahead_pos;
} input_state;


// What taking a field gives
typedef enum {
    input_ok,       // The field, in the value
    input_more,     // The line has no more fields, so a new line is needed
    input_redo,     // The field cannot be read, so INPUT must start again
} input_result;


// Take keys and lines from 'in' from now on, instead of standard input. For
// tests
RT_EXTERN void input_from(FILE* in);


// Read a line, without its end, and without the spaces at the end, which
// the screen editor of the C64 never takes either. Returns false at the end
// of the input, if there was nothing before it; a terminal may have more
// after that
RT_EXTERN bool input_read(void);


// The next key typed for GET, in 'key': a string of one character, or "" if
// no key is waiting. GET never waits, from a terminal or from a pipe, as the
// C64 never waits for a key; from a file a key is always waiting. RETURN is
// CHR$(13), as on the C64, and so is a newline, or CR LF; the key that
// deletes backwards (127 or 8) is CHR$(20), the DEL of the C64. A terminal
// shows nothing of what is typed until INPUT, or the end of the program.
// Returns false at the end of the input, with "" as the key
// TODO: the cursor keys and function keys, which a terminal sends as
//       several characters, once the screen is in place
RT_EXTERN bool input_key(bstring* key);


// Whether the input is not a terminal. A terminal shows what is typed, and
// the newline at the end; otherwise the program writes it, so the output
// looks as on the screen
RT_EXTERN bool input_echo(void);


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
