#ifndef COMMON_INIT_H
#define COMMON_INIT_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include "cbuffer.h"
#include "ustring.h"
#include <runtime.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>


// All global state of the library is here, in 'common', and nowhere else.
// The headers of the library include this one for the types below


// Class of a message, least severe first
typedef enum {
    msg_class_info,
    msg_class_warning,
    msg_class_error,
} msg_class;


// How warnings are reported
typedef enum {
    msg_warnings_show,
    msg_warnings_hide,
    msg_warnings_as_errors,
} msg_warning_mode;


// Globals used by message.c
typedef struct {
    ostream*         out;           // Where messages are written
    msg_warning_mode warning_mode;
    size_t           counts[msg_class_error + 1];

    // The message being built
    bool             building;      // Between msg_begin() and msg_report()
    bool             hidden;        // Not to be reported
    msg_class        cls;
    bool             has_loc;
    location         loc;
    bool             has_source;
    bool             show_source;   // Written even when interactive
    char_buffer      source;        // Copy of the source line
    size_t           column;        // Offset in 'source'
    char_buffer      text;
    ostream          stream;        // Writes to 'text'

    // Set by msg_capture()
    ostream*         saved_out;     // 'out' before, NULL when not capturing
    ostream          capture;       // Writes to the caller's buffer
} msg_data;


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


// Globals used by ustring.c: the hash table of all unique strings, with open
// addressing and linear probing. 'capacity' is a power of two and the table
// is kept at most 3/4 full. The table itself is allocated with xcalloc(), as
// it is replaced when it grows; the strings are allocated from
// runtime.permanent
typedef struct {
    ustring* slots;
    size_t   capacity;
    size_t   count;
} ustr_data;


// Globals used by filename.c
typedef struct {
    char_buffer tried;      // Path being tried by fspec_open()
} fspec_data;


// Globals used by prog.c
typedef struct {
    char_buffer contents;   // Contents of the file prog_load() reads
} prog_data;


// Global data ...
typedef struct {
    bool             interactive;
    jmp_buf*         on_error;  // Where an error goes when interactive, or NULL
    msg_data         msg;
    petscii_settings petscii;
    ustr_data        ustr;
    fspec_data       fspec;
    prog_data        prog;
} common_globals;


// ... and here they are
extern common_globals common;


// Initialize module
void init_common(void);


#endif // COMMON_INIT_H
