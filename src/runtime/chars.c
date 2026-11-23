#include <runtime/char.h>
#include <runtime/chars.h>
#include <stdint.h>


// Test if equals considering upper and lower case equal
bool iequals_zz(const char* str1, const char* str2)
{
    while (*str1) {
        if (to_lower(*str1++) != to_lower(*str2++)) {
            return false;
        }
    }
    return *str2 == '\0';
}


// Test if equals considering upper and lower case equal
bool iequals_rz(char_range str1, const char* str2)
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
const char* uint8_to_hex(digit_buffer* buf, uint8_t num)
{
    char* str = buf->data;
    char* pos = str + 2;
    *pos = '\0';
    *--pos = hex_digits[num & 15]; num >>= 4;
    *--pos = hex_digits[num];
    return str;
}


// Convert 16-bit value to 4-digit hex
const char* uint16_to_hex(digit_buffer* buf, uint16_t num)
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
const char* uint32_to_hex(digit_buffer* buf, uint32_t num)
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
const char* int_to_dec(digit_buffer* buf, int64_t num)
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
const char* uint_to_dec(digit_buffer* buf, uint64_t num)
{
    char* pos = buf->data + sizeof(buf->data);
    *--pos = '\0';
    do {
        *--pos = '0' + (char)(num % 10u);
        num /= 10;
    } while (num);
    return pos;
}
