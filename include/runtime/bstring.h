#ifndef RUNTIME_BSTRING_H
#define RUNTIME_BSTRING_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "chars.h"
#include "types.h"
#include "unicode.h"
#include <stdbool.h>
#include <stddef.h>


// Strings in BASIC programs: immutable, always valid UTF-8, any length, and
// may contain NUL. A 'bstring' is a handle; NULL is the empty string, and
// every function accepts it.
//
// Ownership: arguments are borrowed, results are owned. A function returning
// a bstring gives the caller a new reference, which it must hand on or give
// back with bstr_release(). Exceptions say so, eg. bstr_set() and bstr_swap().
//
// Positions and counts are in code points and start at 0. They are clamped to
// the string like BASIC does ("AB" from position 5 is ""); the checks that
// BASIC turns into errors belong to the caller.


// Set up, called by init_runtime()
void bstr_init(void);


// References
bstring bstr_retain(bstring str);
void    bstr_release(bstring str);
void    bstr_set(bstring* var, bstring str);


// Exchange two strings, each place keeping ownership of what it gets. No
// reference counts change, so nothing can be released twice or leak
static inline void bstr_swap(bstring* a, bstring* b)
{
    bstring tmp = *a;
    *a = *b;
    *b = tmp;
}


// Properties, all O(1)
size_t      bstr_len(bstring str);
size_t      bstr_units(bstring str);
bool        bstr_is_ascii(bstring str);
char_range  bstr_getr(bstring str);
const char* bstr_getz(bstring str);


// Creating
bool    bstr_from_utf8(bstring* out, char_range utf8);
bstring bstr_from_utf8_lenient(char_range bytes);
bstring bstr_from_ascii(char_range ascii);
bstring bstr_from_codepoint(codepoint code);
bstring bstr_from_integer(integer num);
bstring bstr_from_floating(floating num);
bstring bstr_constant(char_range utf8);


// Operations
bstring   bstr_concat(bstring a, bstring b);
void      bstr_append(bstring* var, bstring add);
bstring   bstr_left(bstring str, size_t count);
bstring   bstr_right(bstring str, size_t count);
bstring   bstr_mid(bstring str, size_t start, size_t count);
codepoint bstr_at(bstring str, size_t index);


// Comparing, by code point, which in UTF-8 is the order of the bytes
int  bstr_compare(bstring a, bstring b);
bool bstr_equal(bstring a, bstring b);


// Number of strings allocated and not yet released, for tests and statistics
size_t bstr_live(void);


#endif // RUNTIME_BSTRING_H
