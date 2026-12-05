#ifndef RUNTIME_TERMINAL_H
#define RUNTIME_TERMINAL_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "util.h"


// The keyboard and the screen may change how the terminal works: line
// editing and echo, colours and reverse. They are set back at the end of
// the program, also when it is stopped with Ctrl-C, so the terminal is left
// as it was found


// Make sure the terminal is set back at exit and on SIGINT and SIGTERM.
// Called by the keyboard and the screen when they change it; only the
// first call does something
RT_EXTERN void terminal_hook(void);


#endif // RUNTIME_TERMINAL_H
