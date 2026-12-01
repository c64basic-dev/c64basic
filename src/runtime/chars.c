#include <runtime/char.h>
#include <runtime/chars.h>
#include <runtime/util.h>
#include <float.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>


// Test if equals considering upper and lower case equal
RT_STATIC bool iequals_zz(const char* str1, const char* str2)
{
    while (*str1) {
        if (to_lower(*str1++) != to_lower(*str2++)) {
            return false;
        }
    }
    return *str2 == '\0';
}


// Test if equals considering upper and lower case equal
RT_STATIC bool iequals_rz(char_range str1, const char* str2)
{
    while (str1.len--) {
        if (*str2 == '\0' || to_lower(*str1.str++) != to_lower(*str2++)) {
            return false;
        }
    }
    return *str2 == '\0';
}


// Hex digits to use - we prefer upper case
static const char hex_digits[] = "0123456789ABCDEF";


// Convert 8-bit value to 2-digit hex
RT_STATIC const char* uint8_to_hex(digit_buffer* buf, uint8_t num)
{
    char* str = buf->data;
    char* pos = str + 2;
    *pos = '\0';
    *--pos = hex_digits[num & 15]; num >>= 4;
    *--pos = hex_digits[num];
    return str;
}


// Convert 16-bit value to 4-digit hex
RT_STATIC const char* uint16_to_hex(digit_buffer* buf, uint16_t num)
{
    char* str = buf->data;
    char* pos = str + 4;
    *pos = '\0';
    while (pos > str) {
        *--pos = hex_digits[num & 15]; num >>= 4;
    }
    return pos;
}


// Convert 32-bit value to 8-digit hex
RT_STATIC const char* uint32_to_hex(digit_buffer* buf, uint32_t num)
{
    char* str = buf->data;
    char* pos = str + 8;
    *pos = '\0';
    while (pos > str) {
        *--pos = hex_digits[num & 15]; num >>= 4;
    }
    return pos;
}


// Convert to shortest possible decimal number
RT_STATIC const char* int_to_dec(digit_buffer* buf, int64_t num)
{
    char* pos = buf->data + sizeof(buf->data);
    *--pos = '\0';
    if (num < 0) {
        do {
            *--pos = '0' - (char)(num % 10);
            num /= 10;
        } while (num);
        *--pos = '-';
    } else {
        do {
            *--pos = '0' + (char)(num % 10);
            num /= 10;
        } while (num);
    }
    return pos;
}


// Convert to shortest possible decimal number
RT_STATIC const char* uint_to_dec(digit_buffer* buf, uint64_t num)
{
    char* pos = buf->data + sizeof(buf->data);
    *--pos = '\0';
    do {
        *--pos = '0' + (char)(num % 10u);
        num /= 10;
    } while (num);
    return pos;
}


// Convert to decimal as BASIC prints it, with FLOAT_DIGITS significant
// digits: no leading "0" before the point (".5"), no trailing zeros, and
// exponent form ("1.5E-10", "1E+09") when the number is below .01 or does not
// fit in FLOAT_DIGITS digits. Negative zero gives "0"; infinity and NaN give
// "INF", "-INF" and "NAN"
RT_STATIC const char* float_to_dec(digit_buffer* buf, double num)
{
    char* pos = buf->data;
    if (num != num) {
        memcpy(pos, "NAN", 4);
        return buf->data;
    }
    if (num < 0) {
        *pos++ = '-';
        num = -num;
    }
    if (num > DBL_MAX) {
        memcpy(pos, "INF", 4);
        return buf->data;
    }

    // Let the C library do the correctly rounded conversion to
    // "d.dddddddde+xx", then lay out the digits ourselves
    // PERF: snprintf() pulls in all of printf() and costs a few hundred ns
    // per number; a dedicated float-to-decimal algorithm would be much faster
    char sci[32];
    snprintf(sci, sizeof(sci), "%.*e", FLOAT_DIGITS - 1, num);
    char digits[FLOAT_DIGITS];
    int  count = 0;
    const char* src = sci;
    while (*src != 'e') {
        if (is_digit(*src)) {
            digits[count++] = *src;
        }
        ++src;
    }
    int exp = 0;
    sscanf(src + 1, "%d", &exp);
    while (count > 1 && digits[count - 1] == '0') {
        --count;
    }
    if (count == 1 && digits[0] == '0') {
        exp = 0;
    }

    if (exp >= -2 && exp < FLOAT_DIGITS) {
        if (exp < 0) {
            *pos++ = '.';
            for (int i = -1; i > exp; --i) {
                *pos++ = '0';
            }
            for (int i = 0; i < count; ++i) {
                *pos++ = digits[i];
            }
        } else {
            for (int i = 0; i <= exp; ++i) {
                *pos++ = i < count ? digits[i] : '0';
            }
            if (count > exp + 1) {
                *pos++ = '.';
                for (int i = exp + 1; i < count; ++i) {
                    *pos++ = digits[i];
                }
            }
        }
    } else {
        *pos++ = digits[0];
        if (count > 1) {
            *pos++ = '.';
            for (int i = 1; i < count; ++i) {
                *pos++ = digits[i];
            }
        }
        *pos++ = 'E';
        *pos++ = exp < 0 ? '-' : '+';
        if (exp < 0) {
            exp = -exp;
        }
        if (exp >= 100) {
            *pos++ = (char)('0' + exp / 100);
        }
        *pos++ = (char)('0' + exp / 10 % 10);
        *pos++ = (char)('0' + exp % 10);
    }
    *pos = '\0';
    return buf->data;
}


RT_STATIC dec_to_result dec_to_uint64(uint64_t* value, char_range range)
{
    if (range.len == 0) {
        return dec_missing;
    }
    uint64_t result = 0;
    while (range.len--) {
        const char ch = *range.str++;
        if (!is_digit(ch)) {
            return dec_not_number;
        }
        uint64_t new_result = result * 10u + (ch - '0');
        if (new_result < result) {
            return dec_too_big;
        }
        result = new_result;
    }
    *value = result;
    return dec_ok;
}
