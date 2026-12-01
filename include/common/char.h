#ifndef COMMON_CHAR_H
#define COMMON_CHAR_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include <stdbool.h>


// Line terminator?
static inline bool is_eol(char ch)
{
    return ch == '\0' || ch == '\r' || ch == '\n';
}


#endif // COMMON_CHAR_H
