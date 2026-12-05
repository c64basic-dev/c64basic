#ifndef RUNTIME_KEYBOARD_H
#define RUNTIME_KEYBOARD_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include <stdbool.h>
#include <stddef.h>
#include "istream.h"
#include "types.h"
#include "util.h"


// The keyboard is standard input, std_input, which may be a terminal, a file
// or a pipe. A terminal is set up for what is wanted: for keys, at once and
// without showing them, or for a line, which it edits and shows. It is set
// back at the end of the program, also when it is stopped with Ctrl-C. With
// istream_now it never waits, also not for a pipe


// The state of the keyboard, in runtime_globals
typedef struct {
    int     terminal;           // 1 if a terminal, 0 if not, -1 if not known
    unsigned char ahead[4096];  // Bytes read, but not yet taken
    size_t  ahead_len;
    size_t  ahead_pos;
} keyboard_state;


// Whether the keyboard is a terminal, which shows what is typed, and the
// newline at the end of a line
RT_EXTERN bool keyboard_is_terminal(void);


#endif // RUNTIME_KEYBOARD_H
