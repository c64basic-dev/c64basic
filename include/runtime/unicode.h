#ifndef RUNTIME_UNICODE_H
#define RUNTIME_UNICODE_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "types.h"
#include <stdbool.h>
#include <stdint.h>


// U+FFFD, replaces input that cannot be decoded
#define REPLACEMENT_CHARACTER ((codepoint)0xFFFDu)


// Test if 'code' is a Unicode scalar value: at most MAX_CODEPOINT and not a
// surrogate (U+D800 to U+DFFF). 0 is valid
static inline bool codepoint_valid(codepoint code)
{
    return code <= MAX_CODEPOINT && (code < 0xD800u || code > 0xDFFFu);
}


#endif // RUNTIME_UNICODE_H
