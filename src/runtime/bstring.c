#include <runtime/alloc.h>
#include <runtime/bstring.h>
#include <runtime/char.h>
#include <runtime/chars.h>
#include <runtime/init.h>
#include <runtime/pool.h>
#include <runtime/types.h>
#include <runtime/unicode.h>
#include <runtime/utf8.h>
#include <runtime/util.h>
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>


// Reference count of strings that are never released. A count that reaches
// it by bstr_retain() also stays there: the string leaks instead of being
// released too early, which takes 2^32 - 1 references to one string
#define IMMORTAL UINT32_MAX


// The representation; the UTF-8 follows right after it, then a NUL. The
// cursor caches the byte offset of a code point index, so MID$ stepping
// through a string that is not ASCII need not scan from the start each time
// PERF: the header is 48 bytes (32-bit 'refs' saves nothing yet, as the
// next field is aligned to 8), so strings of 16 bytes or more need a block of
// 128. 'cap' as a size class byte next to 'refs' and the cursor moved out,
// eg. only for strings that are not ASCII, would give 24 bytes, and strings
// up to 39 bytes would fit in 64. Mostly a matter of memory and cache use;
// measure with many short strings before changing it
struct bstring_rep_struct {
    uint32_t refs;      // IMMORTAL for constants and single characters
    size_t units;       // code units (bytes)
    size_t points;      // code points; equal to 'units' means ASCII
    size_t cap;         // size of the whole block, for pool_free()
    size_t cur_unit;    // cursor: byte offset ...
    size_t cur_point;   // ... of this code point index
};


// A string of one ASCII character, laid out like an allocated one
typedef struct {
    bstring_rep rep;
    char        data[2];
} single_char;


// All strings of one ASCII character, so CHR$, MID$(A$,I,1) and the like
// need no allocation. They are constant: being ASCII and IMMORTAL, they are
// never written to, though handed out as non-const bstrings
#define SINGLE(ch)    { { IMMORTAL, 1, 1, 0, 0, 0 }, { (char)(ch), '\0' } }
#define SINGLES_8(ch) SINGLE(ch), SINGLE((ch) + 1), SINGLE((ch) + 2), \
                      SINGLE((ch) + 3), SINGLE((ch) + 4), SINGLE((ch) + 5), \
                      SINGLE((ch) + 6), SINGLE((ch) + 7)
#define SINGLES_32(ch) SINGLES_8(ch), SINGLES_8((ch) + 8), \
                       SINGLES_8((ch) + 16), SINGLES_8((ch) + 24)

static const single_char singles[128] = {
    SINGLES_32(0), SINGLES_32(32), SINGLES_32(64), SINGLES_32(96)
};


// String of the single ASCII character 'ch'
static inline bstring single(unsigned char ch)
{
    assert(ch < 0x80u && offsetof(single_char, data) == sizeof(bstring_rep));
    return (bstring)&singles[ch].rep;
}


// Start of the UTF-8 of 'rep'
static inline char* data_of(bstring rep)
{
    return (char*)(rep + 1);
}


// Allocate string with room for 'room' code units, which must be at least
// 'units', and set it up for 'units' code units and 'points' code points.
// The caller fills in the data; the NUL is put in here
static bstring new_rep(size_t units, size_t points, size_t room)
{
    assert(room >= units);
    if ((double)points > BSTR_MAX_POINTS) {
        out_of_memory();
    }
    size_t size = sizeof(bstring_rep) + room + 1;
    if (size < room) {
        out_of_memory();
    }
    bstring rep    = (bstring)pool_alloc(&runtime.pool, size);
    rep->refs      = 1;
    rep->units     = units;
    rep->points    = points;
    rep->cap       = pool_capacity(size);
    rep->cur_unit  = 0;
    rep->cur_point = 0;
    data_of(rep)[units] = '\0';
    ++runtime.live_strings;
    return rep;
}


// Bytes available for UTF-8 in 'rep', not counting the NUL
static inline size_t room_of(bstring rep)
{
    return rep->cap - sizeof(bstring_rep) - 1;
}


// Make string from 'units' bytes of UTF-8 at 'str' holding 'points' code
// points, known to be valid
static bstring make(const char* str, size_t units, size_t points)
{
    if (units == 0) {
        return NULL;
    }
    if (units == 1 && (unsigned char)*str < 0x80u) {
        return single((unsigned char)*str);
    }
    bstring rep = new_rep(units, points, units);
    memcpy(data_of(rep), str, units);
    return rep;
}


// Count code points in 'utf8', or return SIZE_MAX if it is not valid
static size_t count_valid(char_range utf8)
{
    const char* pos    = utf8.str;
    size_t      left   = utf8.len;
    size_t      points = 0;
    while (left) {
        codepoint code;
        size_t    used = utf8_decode(&code, pos, left);
        if (used == 0) {
            return SIZE_MAX;
        }
        pos  += used;
        left -= used;
        ++points;
    }
    return points;
}


// Byte offset of code point 'index' in 'rep', which must be at most
// rep->points. Scans from the nearest of the start, the cursor and the end,
// and leaves the cursor at the result
static size_t offset_of(bstring rep, size_t index)
{
    assert(index <= rep->points);
    if (rep->units == rep->points) {
        return index;
    }

    const char* data  = data_of(rep);
    size_t      unit  = 0;
    size_t      point = 0;
    if (index >= rep->cur_point) {
        unit  = rep->cur_unit;
        point = rep->cur_point;
    }
    if (rep->points - index < index - point) {
        // Closer to the end: go backwards
        unit  = rep->units;
        point = rep->points;
        while (point > index) {
            codepoint code;
            unit -= utf8_decode_reverse(&code, data + unit, unit);
            --point;
        }
    } else {
        while (point < index) {
            codepoint code;
            unit += utf8_decode(&code, data + unit, rep->units - unit);
            ++point;
        }
    }
    rep->cur_unit  = unit;
    rep->cur_point = point;
    return unit;
}


// Substring of 'count' code points from 'start', both within 'rep'
static bstring sub(bstring rep, size_t start, size_t count)
{
    if (count == 0) {
        return NULL;
    }
    if (start == 0 && count == rep->points) {
        return bstr_retain(rep);
    }
    if (rep->units == rep->points) {
        // ASCII, where a code point is a byte: one character is a constant,
        // as for MID$(A$,I,1) in a loop
        const char* data = data_of(rep) + start;
        return count == 1 ? single((unsigned char)*data) : make(data, count, count);
    }
    size_t begin = offset_of(rep, start);
    size_t end   = offset_of(rep, start + count);
    return make(data_of(rep) + begin, end - begin, count);
}


// Get another reference to 'str', returns 'str'
RT_STATIC bstring bstr_retain(bstring str)
{
    if (str && str->refs != IMMORTAL) {
        ++str->refs;
    }
    return str;
}


// Give back a reference to 'str'
RT_STATIC void bstr_release(bstring str)
{
    if (str && str->refs != IMMORTAL && --str->refs == 0) {
        --runtime.live_strings;
        pool_free(&runtime.pool, str->cap, str);
    }
}


// Store 'str' in '*var', taking over the reference, and release the old value
RT_STATIC void bstr_set(bstring* var, bstring str)
{
    bstring old = *var;
    *var = str;
    bstr_release(old);
}


// Number of code points, LEN()
RT_STATIC size_t bstr_len(bstring str)
{
    return str ? str->points : 0;
}


// Number of code units (bytes)
RT_STATIC size_t bstr_units(bstring str)
{
    return str ? str->units : 0;
}


// Test if all characters are ASCII
RT_STATIC bool bstr_is_ascii(bstring str)
{
    return !str || str->units == str->points;
}


// Get the UTF-8, valid as long as 'str' is
RT_STATIC char_range bstr_getr(bstring str)
{
    if (!str) {
        return range_n("", 0);
    }
    return range_n(data_of(str), str->units);
}


// Get the UTF-8, always followed by a NUL, valid as long as 'str' is
RT_STATIC const char* bstr_getz(bstring str)
{
    return str ? data_of(str) : "";
}


// Make string from UTF-8 - returns false and sets '*out' to NULL if invalid
RT_STATIC bool bstr_from_utf8(bstring* out, char_range utf8)
{
    size_t points = count_valid(utf8);
    if (points == SIZE_MAX) {
        *out = NULL;
        return false;
    }
    *out = make(utf8.str, utf8.len, points);
    return true;
}


// Make string from bytes that may not be valid UTF-8, replacing bad
// sequences with REPLACEMENT_CHARACTER
RT_STATIC bstring bstr_from_utf8_lenient(char_range bytes)
{
    // First pass: the size of the result
    size_t units  = 0;
    size_t points = 0;
    bool   bad    = false;
    for (size_t pos = 0; pos < bytes.len; ) {
        codepoint code;
        size_t    used = utf8_decode(&code, bytes.str + pos, bytes.len - pos);
        if (used == 0) {
            used = utf8_decode_lenient(&code, bytes.str + pos, bytes.len - pos);
            bad  = true;
        }
        units += utf8_size(code);
        pos   += used;
        ++points;
    }
    if (!bad) {
        return make(bytes.str, bytes.len, points);
    }

    // Second pass: decode and encode again
    bstring rep  = new_rep(units, points, units);
    char*   dest = data_of(rep);
    for (size_t pos = 0; pos < bytes.len; ) {
        codepoint code;
        pos  += utf8_decode_lenient(&code, bytes.str + pos, bytes.len - pos);
        dest += utf8_encode(dest, code);
    }
    assert(dest == data_of(rep) + units);
    return rep;
}


// Make string from ASCII, which the caller knows it is
RT_STATIC bstring bstr_from_ascii(char_range ascii)
{
#ifndef NDEBUG
    for (size_t i = 0; i < ascii.len; ++i) {
        assert((unsigned char)ascii.str[i] < 0x80u);
    }
#endif
    return make(ascii.str, ascii.len, ascii.len);
}


// Make string of one character, CHR$; 'code' must be valid
RT_STATIC bstring bstr_from_codepoint(codepoint code)
{
    assert(codepoint_valid(code));
    if (code < 0x80u) {
        return single((unsigned char)code);
    }
    char   buf[UTF8_MAX_UNITS];
    size_t units = utf8_encode(buf, code);
    return make(buf, units, 1);
}


// Make decimal string of 'num', without the leading space of STR$
RT_STATIC bstring bstr_from_integer(integer num)
{
    digit_buffer buf;
    return bstr_from_ascii(range_z(int_to_dec(&buf, num)));
}


// Make decimal string of 'num' as BASIC prints it, without the leading space
// of STR$
RT_STATIC bstring bstr_from_floating(floating num)
{
    digit_buffer buf;
    return bstr_from_ascii(range_z(float_to_dec(&buf, num)));
}


// Make string that is never released, eg. for literals in a program. 'utf8'
// must be valid
RT_STATIC bstring bstr_str(floating num)
{
    digit_buffer buf;
    const char* digits = float_to_dec(&buf, num);
    char text[sizeof(buf.data) + 1];
    text[0] = ' ';
    size_t len = strlen(digits);
    memcpy(text + (num < 0 ? 0 : 1), digits, len + 1);
    return bstr_from_ascii(range_z(text));
}


// Copy to 'out' the characters of 'text' that make a number, skipping
// spaces: a sign, digits, a point and digits, and an exponent with a sign
// and digits, any of them left out. 'out' has room for all of 'text'.
// Returns how much of 'text' the number takes, spaces after it included
static size_t collect_number(char* out, char_range text)
{
    size_t n = 0;
    size_t i = 0;
    int part = 0;   // 0: start, 1: digits, 2: after the point, 4: after E,
                    // 5: digits of the exponent
    for (; i < text.len; ++i) {
        char ch = text.str[i];
        if (ch == ' ') {
            continue;
        }
        if (part == 0 && (ch == '+' || ch == '-')) {
            part = 1;
        } else if (part <= 2 && is_digit(ch)) {
            part = part == 0 ? 1 : part;
        } else if (part <= 1 && ch == '.') {
            part = 2;
        } else if (part <= 2 && (ch == 'E' || ch == 'e')) {
            part = 4;
        } else if (part == 4 && (ch == '+' || ch == '-')) {
            part = 5;
        } else if (part >= 4 && is_digit(ch)) {
            part = 5;
        } else {
            break;
        }
        out[n++] = ch;
    }
    out[n] = '\0';
    return i;
}


RT_STATIC bool text_val(char_range text, floating* value)
{
    char* number = (char*)xmalloc(text.len + 1);
    size_t used = collect_number(number, text);
    // strtod() converts nothing in eg. "-" or "E5", which leaves 0, and
    // stops before an exponent without digits
    floating num = strtod(number, NULL);
    xfree(number);
    *value = num == 0 ? 0 : num;    // Not -0
    return used == text.len;
}


RT_STATIC floating bstr_val(bstring str)
{
    floating value;
    text_val(bstr_getr(str), &value);
    return value;
}


RT_STATIC bstring bstr_constant(char_range utf8)
{
    size_t points = count_valid(utf8);
    assert(points != SIZE_MAX);
    bstring rep = make(utf8.str, utf8.len, points);
    if (rep && rep->refs != IMMORTAL) {
        rep->refs = IMMORTAL;
        --runtime.live_strings;
    }
    return rep;
}


// Make 'a' followed by 'b'
RT_STATIC bstring bstr_concat(bstring a, bstring b)
{
    if (!a) {
        return bstr_retain(b);
    }
    if (!b) {
        return bstr_retain(a);
    }
    size_t  units = a->units + b->units;
    if (units < a->units) {
        out_of_memory();
    }
    bstring rep = new_rep(units, a->points + b->points, units);
    memcpy(data_of(rep), data_of(a), a->units);
    memcpy(data_of(rep) + a->units, data_of(b), b->units);
    return rep;
}


// Append 'add' to '*var': in place when no one else has the string and there
// is room, otherwise in a new string with room to grow, so appending in a
// loop takes amortized linear time
RT_STATIC void bstr_append(bstring* var, bstring add)
{
    bstring str = *var;
    if (!add) {
        return;
    }
    if (!str) {
        *var = bstr_retain(add);
        return;
    }
    size_t units = str->units + add->units;
    if (units < str->units) {
        out_of_memory();
    }
    if (str->refs == 1 && units <= room_of(str)) {
        if ((double)(str->points + add->points) > BSTR_MAX_POINTS) {
            out_of_memory();
        }
        // One character, as usual in a loop, without a call of memcpy()
        if (add->units == 1) {
            data_of(str)[str->units] = data_of(add)[0];
        } else {
            memcpy(data_of(str) + str->units, data_of(add), add->units);
        }
        str->units  = units;
        str->points += add->points;
        data_of(str)[units] = '\0';
        return;
    }
    size_t  room = units < SIZE_MAX / 2 ? units * 2 : units;
    bstring rep  = new_rep(units, str->points + add->points, room);
    memcpy(data_of(rep), data_of(str), str->units);
    memcpy(data_of(rep) + str->units, data_of(add), add->units);
    *var = rep;
    bstr_release(str);
}


// First 'count' characters, LEFT$
RT_STATIC bstring bstr_left(bstring str, size_t count)
{
    size_t len = bstr_len(str);
    return sub(str, 0, count < len ? count : len);
}


// Last 'count' characters, RIGHT$
RT_STATIC bstring bstr_right(bstring str, size_t count)
{
    size_t len = bstr_len(str);
    if (count > len) {
        count = len;
    }
    return sub(str, len - count, count);
}


// Up to 'count' characters from 'start', MID$
RT_STATIC bstring bstr_mid(bstring str, size_t start, size_t count)
{
    size_t len = bstr_len(str);
    if (start >= len) {
        return NULL;
    }
    if (count > len - start) {
        count = len - start;
    }
    return sub(str, start, count);
}


// Code point at 'index', which must be less than bstr_len(); ASC for index 0
RT_STATIC codepoint bstr_at(bstring str, size_t index)
{
    assert(index < bstr_len(str));
    if (str->units == str->points) {
        return (unsigned char)data_of(str)[index];
    }
    size_t    unit = offset_of(str, index);
    codepoint code;
    utf8_decode(&code, data_of(str) + unit, str->units - unit);
    return code;
}


// Compare: negative, zero or positive as 'a' is less than, equal to or
// greater than 'b'
RT_STATIC int bstr_compare(bstring a, bstring b)
{
    size_t a_units = bstr_units(a);
    size_t b_units = bstr_units(b);
    size_t common  = a_units < b_units ? a_units : b_units;
    int    diff    = common ? memcmp(bstr_getz(a), bstr_getz(b), common) : 0;
    if (diff) {
        return diff;
    }
    return (a_units > b_units) - (a_units < b_units);
}


// Test if equal
RT_STATIC bool bstr_equal(bstring a, bstring b)
{
    if (a == b) {
        return true;
    }
    size_t units = bstr_units(a);
    return units == bstr_units(b)
        && memcmp(bstr_getz(a), bstr_getz(b), units) == 0;
}


// Number of strings allocated and not yet released
RT_STATIC size_t bstr_live(void)
{
    return runtime.live_strings;
}
