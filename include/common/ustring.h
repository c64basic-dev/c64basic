#ifndef COMMON_USTRING_H
#define COMMON_USTRING_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include <runtime.h>
#include <stddef.h>


// Unique strings: all strings with the same value share one representation,
// so two ustrings are equal if and only if the pointers are equal. A ustring
// is never released and never becomes invalid. Its hash key is computed once,
// when it is created, and may be used by others, eg. in symbol tables.


// Representation of a unique string
typedef struct {
    char_range text;    // Guaranteed to be nul-terminated
    size_t     hash;    // Precomputed hash key
} uniq_string;


// Handle of a unique string
typedef const uniq_string* ustring;


// Get the unique string with the given value, created if not seen before.
// A char_range may contain '\0' characters
ustring ustr_get_z(const char* str);
ustring ustr_get_n(const char* str, size_t len);
ustring ustr_get_r(char_range str);


// Hash function used for ustrings
size_t ustr_hash(char_range str);


#endif // COMMON_USTRING_H
