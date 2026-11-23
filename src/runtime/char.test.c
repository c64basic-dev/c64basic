#include <runtime/char.h>
#include <testing.h>
#include <ctype.h>
#include <limits.h>
#include "test_runtime.h"


void test_char(void)
{
    for (char ch = CHAR_MIN; ; ++ch) {
        unsigned char u = (unsigned char)ch;
        TEST(is_lower(ch) == !!islower(u));
        TEST(is_upper(ch) == !!isupper(u));
        TEST(is_alpha(ch) == !!isalpha(u));
        TEST(is_digit(ch) == !!isdigit(u));
        TEST(to_lower(ch) == (char)tolower(u));
        if (ch == CHAR_MAX) {
            break;
        }
    }
}
