#include <common.h>
#include <testing.h>
#include <limits.h>
#include "test_common.h"


void test_char(void)
{
    for (char ch = CHAR_MIN;; ++ch) {
        if (ch == '\0' || ch == '\r' || ch == '\n') {
            TEST(is_eol(ch));
        } else {
            TEST(!is_eol(ch));
        }
        if (ch == CHAR_MAX) {
            break;
        }
    }
}
