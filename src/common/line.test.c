#include <common.h>
#include <testing.h>
#include <limits.h>
#include "test_common.h"


void test_line(void)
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

    static const char foo[] = "foo";
    static const char bar[] = "bar...\r";
    static const char baz[] = "baz..\n";

    TEST(skip_to_eol(foo) == foo + 3);
    TEST(skip_to_eol(bar) == bar + 6);
    TEST(skip_to_eol(baz) == baz + 5);
}
