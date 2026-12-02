#ifndef COMMON_CHARS_H
#define COMMON_CHARS_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include "char.h"


// Find end of the line
static inline const char* skip_to_eol(const char* str)
{
    while (!is_eol(*str)) {
        ++str;
    }
    return str;
}


const char* skip_floating(const char* str);


#endif // COMMON_CHARS_H
