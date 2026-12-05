#ifndef RUNTIME_ISTREAM_H
#define RUNTIME_ISTREAM_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include <stdbool.h>
#include <stdio.h>
#include "types.h"
#include "util.h"


// Abstract input, as ostream is abstract output: INPUT, INPUT#, GET and GET#
// read bytes of UTF-8 from an istream, whatever it reads from: the keyboard,
// which is a terminal, a file or a pipe, or later a channel of a disk


// How a byte is wanted. A terminal must be set up for each: GET wants keys
// at once, without showing them, and INPUT wants a line, which the terminal
// edits and shows. Other streams only tell whether they may wait
typedef enum {
    istream_now,    // A byte if one has come, otherwise ISTREAM_NONE
    istream_wait,   // A byte, waiting for it; a terminal gives keys
    istream_line,   // A byte of a line, waiting for it; a terminal edits it
} istream_how;


// What get_fn gives instead of a byte
#define ISTREAM_END     (-1)    // The input has ended
#define ISTREAM_NONE    (-2)    // Nothing has come yet, with istream_now


// Basic input operation: the next byte, 0 to 255, or ISTREAM_END, or with
// istream_now ISTREAM_NONE
typedef int get_fn(void* user, istream_how how);


// Abstract input stream. 'ahead' is a byte istream_peek() has taken, or
// ISTREAM_NONE. A 'keyboard' gives keys and lines as typed: a new line, LF,
// CR or CR LF, is RETURN, the key that deletes backwards is DEL, and spaces
// at the end of a line are not taken, as the screen editor of the C64 never
// takes them. Any other stream, such as a file on disk, gives its bytes as
// they are, and a line ends at CR, CHR$(13), only
typedef struct {
    get_fn*  get;
    void*    user;
    int      ahead;
    bool     keyboard;
} istream;


// The keyboard, which is standard input
RT_EXTERN istream std_input;


// Set up a stream reading through 'get', which is not a keyboard
RT_EXTERN void istream_init(istream* in, get_fn* get, void* user);


// Set up a stream reading 'file' as a keyboard, which never gives
// ISTREAM_NONE; for tests
RT_EXTERN void istream_file(istream* in, FILE* file);


// The next byte, or ISTREAM_END or ISTREAM_NONE
RT_EXTERN int istream_get(istream* in, istream_how how);


// The next byte, as istream_get(), but left for the next istream_get()
RT_EXTERN int istream_peek(istream* in, istream_how how);


#endif // RUNTIME_ISTREAM_H
