#ifndef COMMON_LINE_H
#define COMMON_LINE_H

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


// Find end of the line
static inline const char* skip_to_eol(const char* str)
{
    while (!is_eol(*str)) {
        ++str;
    }
    return str;
}


#endif // COMMON_LINE_H
