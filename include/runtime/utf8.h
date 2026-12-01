#ifndef RUNTIME_UTF8_H
#define RUNTIME_UTF8_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "unicode.h"
#include "util.h"
#include <stddef.h>


// NOTE:
// I don't think the decode-functions need to handle max==0 and can
// be optimized. The calling code will need to handle the boundaries
// itself and max==0 will be the stop-condition for the caller.
// This is partly a consequence of strings not being nul-terminated.
// It is only partly a consequence because utf8_decode_reverse() would
// not see a nul-terminator.


// Most code units in the encoding of a valid code point
#define UTF8_MAX_UNITS 4


// PRIVATE - do not call these directly. They do the work of the inline
// functions below for everything but ASCII, which those handle themselves,
// and they assert that they are not given ASCII
RT_EXTERN size_t utf8_size_long(codepoint code);
RT_EXTERN size_t utf8_encode_long(char* begin, codepoint code);
RT_EXTERN size_t utf8_decode_long(codepoint* code, const char* begin, size_t max);
RT_EXTERN size_t utf8_decode_lenient_long(codepoint* code, const char* begin, size_t max);
RT_EXTERN size_t utf8_decode_reverse_long(codepoint* code, const char* end, size_t max);


// Get number of code units needed to encode 'code'
// Returns 0 if 'code' is not a valid code point
static inline size_t utf8_size(codepoint code)
{
    return code < 0x80u ? 1 : utf8_size_long(code);
}


// Encode 'code' at 'begin' - returns number of code units written, at most
// UTF8_MAX_UNITS. If 'code' is not valid, 0 is returned and nothing is
// written. 0 is a valid code point, encoded as a single 0
static inline size_t utf8_encode(char* begin, codepoint code)
{
    if (code < 0x80u) {
        *begin = (char)code;
        return 1;
    }
    return utf8_encode_long(begin, code);
}


// Decode 'code' from 'begin' - returns number of code units read
//
// At most 'max' code units are read. If the sequence is not well-formed,
// is overlong, is cut off by 'max', or encodes a surrogate or a value above
// MAX_CODEPOINT, 'code' is set to REPLACEMENT_CHARACTER and 0 is returned.
// A valid encoding of U+FFFD itself returns its length, which tells the two
// apart.
//
// 0 is a valid code point
static inline size_t utf8_decode(codepoint* code, const char* begin, size_t max)
{
    if (max && (unsigned char)*begin < 0x80u) {
        *code = (unsigned char)*begin;
        return 1;
    }
    return utf8_decode_long(code, begin, max);
}


// Decode 'code' from 'begin' - returns number of code units read
//
// At most 'max' code units are read. Like utf8_decode(), except that a bad
// sequence is consumed and replaced: the first code unit and all
// continuation bytes (10xxxxxx) following it are read, and 'code' is set to
// REPLACEMENT_CHARACTER. So the result may exceed UTF8_MAX_UNITS. Valid
// sequences are never swallowed, as they never begin with a continuation
// byte.
//
// If 'max' is 0, 'code' is set to REPLACEMENT_CHARACTER and 0 is returned.
// In all other cases a positive value is returned.
//
// 0 is a valid code point
static inline size_t utf8_decode_lenient(codepoint* code, const char* begin,
                                         size_t max)
{
    if (max && (unsigned char)*begin < 0x80u) {
        *code = (unsigned char)*begin;
        return 1;
    }
    return utf8_decode_lenient_long(code, begin, max);
}


// Decode 'code' backwards from 'end' - returns number of code units read
//
// At most 'max' code units before 'end' are read. Like utf8_decode(), the
// sequence ending at 'end' must be valid, or 'code' is set to
// REPLACEMENT_CHARACTER and 0 is returned. There is no lenient variant, as
// decoding bad sequences backwards would not split them the same way as
// decoding forwards.
static inline size_t utf8_decode_reverse(codepoint* code, const char* end,
                                         size_t max)
{
    if (max && (unsigned char)end[-1] < 0x80u) {
        *code = (unsigned char)end[-1];
        return 1;
    }
    return utf8_decode_reverse_long(code, end, max);
}


#endif // RUNTIME_UTF8_H
