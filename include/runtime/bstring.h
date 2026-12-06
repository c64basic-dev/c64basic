#ifndef RUNTIME_BSTRING_H
#define RUNTIME_BSTRING_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "chars.h"
#include "types.h"
#include "unicode.h"
#include "util.h"
#include <stdbool.h>
#include <stddef.h>


// Strings in BASIC programs: immutable, always valid UTF-8, any length, and
// may contain NUL. A 'bstring' is a handle; NULL is the empty string, and
// every function accepts it.
//
// A string has at most BSTR_MAX_POINTS code points, 2^48, about 281 million
// million; more is out of memory. As each takes at least a byte, that is
// more than the address space a program gets on 64-bit Linux, Windows and
// macOS, mostly 2^47 bytes, unless it asks for the larger ones of newer
// processors, and beyond any memory and swap today.
//
// The bound is for optimizing: LEN is then at most 2^48, below 2^53, where
// every whole number is exact as a double, so analyse_integers() can give
// a variable that LEN is put into bounds, and the compiler can keep it as a
// C integer. The address space of the computer is no such bound, as it can
// be up to 2^56 bytes, so the run-time support makes this one hold
#define BSTR_MAX_POINTS 281474976710656.0


// Ownership: arguments are borrowed, results are owned. A function returning
// a bstring gives the caller a new reference, which it must hand on or give
// back with bstr_release(). Exceptions say so, eg. bstr_set() and bstr_swap().
//
// Positions and counts are in code points and start at 0. They are clamped to
// the string like BASIC does ("AB" from position 5 is ""); the checks that
// BASIC turns into errors belong to the caller.


// References
RT_EXTERN bstring bstr_retain(bstring str);
RT_EXTERN void    bstr_release(bstring str);
RT_EXTERN void    bstr_set(bstring* var, bstring str);


// Exchange two strings, each place keeping ownership of what it gets. No
// reference counts change, so nothing can be released twice or leak
static inline void bstr_swap(bstring* a, bstring* b)
{
    bstring tmp = *a;
    *a = *b;
    *b = tmp;
}


// Properties, all O(1)
RT_EXTERN size_t      bstr_len(bstring str);
RT_EXTERN size_t      bstr_units(bstring str);
RT_EXTERN bool        bstr_is_ascii(bstring str);
RT_EXTERN char_range  bstr_getr(bstring str);
RT_EXTERN const char* bstr_getz(bstring str);


// Creating
RT_EXTERN bool    bstr_from_utf8(bstring* out, char_range utf8);
RT_EXTERN bstring bstr_from_utf8_lenient(char_range bytes);
RT_EXTERN bstring bstr_from_ascii(char_range ascii);
RT_EXTERN bstring bstr_from_codepoint(codepoint code);
RT_EXTERN bstring bstr_from_integer(integer num);
RT_EXTERN bstring bstr_from_floating(floating num);
RT_EXTERN bstring bstr_constant(char_range utf8);


// Operations
RT_EXTERN bstring   bstr_concat(bstring a, bstring b);
RT_EXTERN void      bstr_append(bstring* var, bstring add);
RT_EXTERN bstring   bstr_left(bstring str, size_t count);
RT_EXTERN bstring   bstr_right(bstring str, size_t count);
RT_EXTERN bstring   bstr_mid(bstring str, size_t start, size_t count);
RT_EXTERN codepoint bstr_at(bstring str, size_t index);


// STR$: 'num' as PRINT writes it, a space or a minus first, but without the
// space after it
RT_EXTERN bstring bstr_str(floating num);


// VAL: the number at the start of 'str', read as the C64 reads it: spaces
// are ignored everywhere, and it ends at the first character that cannot
// go on, so "12AB" is 12 and "", "." and "AB" are 0. A number too large
// gives infinity, which the caller turns into an error
RT_EXTERN floating bstr_val(bstring str);


// The number of 'text' as VAL reads it, in '*value'. Returns whether the
// number is all of 'text', spaces ignored, as INPUT needs; "" is 0, and so
// is all of it
RT_EXTERN bool text_val(char_range text, floating* value);


// Comparing, by code point, which in UTF-8 is the order of the bytes
RT_EXTERN int  bstr_compare(bstring a, bstring b);
RT_EXTERN bool bstr_equal(bstring a, bstring b);


// Number of strings allocated and not yet released, for tests and statistics
RT_EXTERN size_t bstr_live(void);


#endif // RUNTIME_BSTRING_H
