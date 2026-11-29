#ifndef RUNTIME_CMDLINE_H
#define RUNTIME_CMDLINE_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "chars.h"


// Get name under which this program was called (including directory)
char_range cmdline_ego(void);


#endif // RUNTIME_CMDLINE_H
