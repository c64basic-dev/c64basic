#ifndef RUNTIME_PRINT_H
#define RUNTIME_PRINT_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "ostream.h"
#include "types.h"
#include "util.h"


// What PRINT does, shared by the editor and compiled programs


// Write 'num' as PRINT writes a number: a minus or a space before it, and a
// space after it
RT_EXTERN void print_number(ostream* out, floating num);


// End a line, as PRINT without ';' or ',' at the end
RT_EXTERN void print_newline(ostream* out);


// End the output of a program: a newline, unless at the beginning of a line
RT_EXTERN void print_finish(ostream* out);


#endif // RUNTIME_PRINT_H
