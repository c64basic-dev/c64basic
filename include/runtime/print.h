#ifndef RUNTIME_PRINT_H
#define RUNTIME_PRINT_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "ostream.h"
#include "types.h"
#include "util.h"
#include <stddef.h>


// What PRINT does, shared by the editor and compiled programs


// Write 'num' as PRINT writes a number: a minus or a space before it, and a
// space after it
RT_EXTERN void print_number(ostream* out, floating num);


// End a line, as PRINT without ';' or ',' at the end
RT_EXTERN void print_newline(ostream* out);


// End the output of a program: a newline, unless at the beginning of a
// line, and on the screen, colours and reverse are turned off
RT_EXTERN void print_finish(ostream* out);


// The comma of PRINT: spaces up to the next column that is a multiple of 10,
// always at least one, as on the C64
RT_EXTERN void print_comma(ostream* out);


// TAB(column) of PRINT: spaces up to 'column', none if already there or
// past it. The C64 moves the cursor right, which leaves what is on the
// screen, and so does screen mode; to a stream, spaces are the same, as
// with PRINT# on the C64
RT_EXTERN void print_tab(ostream* out, size_t column);


// SPC(count) of PRINT: 'count' spaces, see print_tab()
RT_EXTERN void print_spc(ostream* out, size_t count);


#endif // RUNTIME_PRINT_H
