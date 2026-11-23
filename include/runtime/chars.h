#ifndef RUNTIME_CHARS_H
#define RUNTIME_CHARS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>


// Reference to character data
typedef struct {
    const char* str;
    size_t      len;
} char_range;


// Buffer with number converted to decimal or hex
typedef struct {
    char data[sizeof(intmax_t)*3+1];
} digit_buffer;


// Test if equal
static inline bool equals_zz(const char* str1, const char* str2)
{
    return strcmp(str1, str2) == 0;
}


// Test if equal
static inline bool equals_zn(const char* str1, const char* str2, size_t len2)
{
    while (len2--) {
        char ch1 = *str1++;
        char ch2 = *str2++;
        if (ch1 != ch2 || ch1 == '\0') {
            return false;
        }
    }
    return *str1 == '\0';
}


// Test if equal
static inline bool equals_rz(char_range str1, const char* str2)
{
    return equals_zn(str2, str1.str, str1.len);
}


// Create from null-terminated string
static inline char_range range_z(const char* str)
{
    char_range range = { str, strlen(str) };
    return range;
}


// Create from block
static inline char_range range_n(const char* str, size_t len)
{
    char_range range = { str, len };
    return range;
}


// Create from begin-end pair
static inline char_range range_begin_end(const char* begin, const char* end)
{
    char_range range = { begin, (size_t)(end - begin) };
    return range;
}


// Test for equality considering upper and lower case equal
bool iequals_zz(const char* str1, const char* str2);
bool iequals_rz(char_range str1, const char* str2);


// Numeric conversions
const char* uint8_to_hex(digit_buffer* buf, uint8_t num);
const char* uint16_to_hex(digit_buffer* buf, uint16_t num);
const char* uint32_to_hex(digit_buffer* buf, uint32_t num);
const char* int_to_dec(digit_buffer* buf, int64_t num);
const char* uint_to_dec(digit_buffer* buf, uint64_t num);


#endif // RUNTIME_CHARS_H
