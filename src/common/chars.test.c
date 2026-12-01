#include <common.h>
#include <testing.h>
#include "test_common.h"


void test_chars(void)
{
    static const char foo[] = "foo";
    static const char bar[] = "bar...\r";
    static const char baz[] = "baz..\n";

    TEST(skip_to_eol(foo) == foo + 3);
    TEST(skip_to_eol(bar) == bar + 6);
    TEST(skip_to_eol(baz) == baz + 5);
}
