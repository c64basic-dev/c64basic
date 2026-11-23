#include <runtime/unicode.h>
#include <testing.h>
#include "test_runtime.h"


void test_unicode(void)
{
    TEST(codepoint_valid(0));
    TEST(codepoint_valid(0x7Fu));
    TEST(codepoint_valid(0xD7FFu));
    TEST(!codepoint_valid(0xD800u));
    TEST(!codepoint_valid(0xDBFFu));
    TEST(!codepoint_valid(0xDC00u));
    TEST(!codepoint_valid(0xDFFFu));
    TEST(codepoint_valid(0xE000u));
    TEST(codepoint_valid(0xFFFEu));
    TEST(codepoint_valid(0xFFFFu));
    TEST(codepoint_valid(REPLACEMENT_CHARACTER));
    TEST(codepoint_valid(MAX_CODEPOINT));
    TEST(!codepoint_valid(MAX_CODEPOINT + 1));
    TEST(!codepoint_valid(0xFFFFFFFFu));
}
