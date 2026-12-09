#ifndef RUNTIME_KEYBOARD_H
#define RUNTIME_KEYBOARD_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "chars.h"
#include "istream.h"
#include "types.h"
#include "util.h"


// The keyboard is standard input, std_input, which may be a terminal, a file
// or a pipe. A terminal is set up for what is wanted: for keys, at once and
// without showing them, or for a line, which it edits and shows. It is set
// back at the end of the program, also when it is stopped with Ctrl-C. From
// a terminal, a to z become A to Z, as on the C64, unless 'keep_case', and
// the cursor and function keys become the codes of the C64 for GET. Keys a
// program put in the keyboard buffer in the memory, at 631 with their number
// at 198, come first, as on the C64. With
// istream_now it does not wait for a terminal, and at most a millisecond
// for a pipe


// The state of the keyboard, in runtime_globals
typedef struct {
    int     terminal;           // 1 if a terminal, 0 if not, -1 if not known
    bool    keep_case;          // --keep-case: a to z stay as typed
    unsigned char ahead[4096];  // Bytes read, but not yet taken
    size_t  ahead_len;
    size_t  ahead_pos;
    unsigned char key[4];       // The UTF-8 of a key turned into a code of
    size_t  key_len;            // the C64, such as {UP}, or taken from the
                                // keyboard buffer, not yet taken
    size_t  key_pos;
    unsigned char held;         // The key last typed, as 197 has it
    uint64_t held_at;           // When, in jiffies
} keyboard_state;


// Whether the keyboard is a terminal, which shows what is typed, and the
// newline at the end of a line
RT_EXTERN bool keyboard_is_terminal(void);


// Make a terminal take lines again, and show them, as before the first GET.
// Safe in a signal handler
RT_EXTERN void keyboard_restore(void);


// After a POKE of 198, the number of keys in the keyboard buffer at 631, as
// on the C64: more than 10 are 10. With 0, keys typed in a terminal and not
// yet taken are dropped too, as POKE 198,0 is how a C64 program drops keys
// typed before it asks
RT_EXTERN void keyboard_keys_poked(void);


// As the C64 does 60 times a second: move keys typed, or read, and not yet
// taken into the keyboard buffer at 631, as long as there is room, so 198
// counts them. It does not wait for a key. A key that is not in PETSCII is
// dropped. Returns false at the end of the input, after which no key comes
RT_EXTERN bool keyboard_tick(void);


// The key held down, as 197 has it on the C64: the number of the key in its
// keyboard, or 64 for none. A terminal tells when a key is typed, not when
// it is let go, so a key is held from when it was typed until no more of it
// has come for KEYBOARD_HELD_JIFFIES: as long as it repeats. Keys typed go
// into the keyboard buffer as with keyboard_tick(), and when it is full they
// are dropped, as on the C64
RT_EXTERN unsigned keyboard_held(void);


// The code of the C64 for a key that a terminal sends as the escape sequence
// ESC 'intro' 'params' 'final', where 'intro' is '[' or 'O': {UP}, {F1} and
// so on, with SHIFT+Home as {CLR}; 0 for a key the C64 does not have
RT_EXTERN unsigned keyboard_escape_code(char intro, char_range params, char final);


#endif // RUNTIME_KEYBOARD_H
