#include <runtime.h>
#include <common/chars.h>


// Skip past floating point number
const char* skip_floating(const char* str)
{
    if (*str == '+' || *str == '-') {
        ++str;
    }
    while (is_digit(*str)) {
        ++str;
    }
    if (*str == '.') {
        ++str;
        while (is_digit(*str)) {
            ++str;
        }
    }
    if (*str == 'E' || *str == 'e') {
        ++str;
        if (*str == '+' || *str == '-') {
            ++str;
        }
        while (is_digit(*str)) {
            ++str;
        }
    }
    return str;
}
