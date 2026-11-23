#ifndef RUNTIME_UNICODE_H
#define RUNTIME_UNICODE_H

#include <stdbool.h>
#include <stdint.h>


// Unicode code point
typedef uint32_t codepoint;


// Largest code point
#define MAX_CODEPOINT ((codepoint)0x10FFFFu)


// U+FFFD, replaces input that cannot be decoded
#define REPLACEMENT_CHARACTER ((codepoint)0xFFFDu)


// Test if 'code' is a Unicode scalar value: at most MAX_CODEPOINT and not a
// surrogate (U+D800 to U+DFFF). 0 is valid
static inline bool codepoint_valid(codepoint code)
{
    return code <= MAX_CODEPOINT && (code < 0xD800u || code > 0xDFFFu);
}


#endif // RUNTIME_UNICODE_H
