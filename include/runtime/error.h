#ifndef RUNTIME_ERROR_H
#define RUNTIME_ERROR_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "util.h"


// Terminate!
NORETURN RT_EXTERN void die(void);
NORETURN RT_EXTERN void panic(const char* format, ...);


#endif // RUNTIME_ERROR_H
