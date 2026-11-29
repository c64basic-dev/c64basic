#ifndef COMMON_INIT_H
#define COMMON_INIT_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include <stdbool.h>


// Global data ...
typedef struct {
    bool interactive;
} common_globals;


// ... and here they are
extern common_globals common;


// Initialize module
void init_common(void);


#endif // COMMON_INIT_H
