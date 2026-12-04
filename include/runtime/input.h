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


// Lines typed on the keyboard, which is standard input, as INPUT takes them
// apart. As on the C64, a line holds fields separated by ',': spaces before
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
    int     echo;   // 1 if standard input is not a terminal, 0 if it is, -1
                    // if not known yet
} input_state;


// What taking a field gives
typedef enum {
    input_ok,       // The field, in the value
    input_more,     // The line has no more fields, so a new line is needed
    input_redo,     // The field cannot be read, so INPUT must start again
} input_result;


// Read a line from 'in', without its end, and without the spaces at the end,
// which the screen editor of the C64 never takes either. Returns false at
// the end of the input, if there was nothing before it
RT_EXTERN bool input_read(FILE* in);


// Whether standard input is not a terminal. A terminal shows what is typed,
// and the newline at the end; otherwise the program writes it, so the output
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
