#include <runtime/chars.h>
#include <runtime/keyboard.h>
#include <testing.h>
#include "test_runtime.h"


// The code for ESC 'intro' 'params' 'final'
static unsigned code_of(char intro, const char* params, char final)
{
    return keyboard_escape_code(intro, range_z(params), final);
}


// The cursor keys, as xterm sends them in either mode, also with SHIFT
static void test_keyboard_cursor(void)
{
    TEST(code_of('[', "", 'A') == 145);
    TEST(code_of('[', "", 'B') == 17);
    TEST(code_of('[', "", 'C') == 29);
    TEST(code_of('[', "", 'D') == 157);
    TEST(code_of('O', "", 'A') == 145);
    TEST(code_of('O', "", 'D') == 157);
    TEST(code_of('[', "1;2", 'A') == 145);
    TEST(code_of('[', "", 'H') == 19);
    TEST(code_of('O', "", 'H') == 19);
    TEST(code_of('[', "1;2", 'H') == 147);
    TEST(code_of('[', "1~", '~') == 0);     // The '~' is the final, not a parameter
    TEST(code_of('[', "1", '~') == 19);
    TEST(code_of('[', "7", '~') == 19);
    TEST(code_of('[', "1;2", '~') == 147);
    TEST(code_of('[', "2", '~') == 148);
}


// The function keys, which the C64 numbers F1, F3, F5, F7 and then the
// even ones with SHIFT
static void test_keyboard_function(void)
{
    TEST(code_of('O', "", 'P') == 133);
    TEST(code_of('O', "", 'Q') == 137);
    TEST(code_of('O', "", 'R') == 134);
    TEST(code_of('O', "", 'S') == 138);
    TEST(code_of('[', "1;5", 'P') == 133);
    TEST(code_of('[', "11", '~') == 133);
    TEST(code_of('[', "12", '~') == 137);
    TEST(code_of('[', "13", '~') == 134);
    TEST(code_of('[', "14", '~') == 138);
    TEST(code_of('[', "15", '~') == 135);
    TEST(code_of('[', "17", '~') == 139);
    TEST(code_of('[', "18", '~') == 136);
    TEST(code_of('[', "19", '~') == 140);
    TEST(code_of('[', "15;2", '~') == 135);
}


// Keys the C64 does not have
static void test_keyboard_unknown(void)
{
    TEST(code_of('[', "3", '~') == 0);      // Delete
    TEST(code_of('[', "5", '~') == 0);      // Page Up
    TEST(code_of('[', "20", '~') == 0);     // F9
    TEST(code_of('[', "", 'F') == 0);       // End
    TEST(code_of('[', "", 'Z') == 0);       // SHIFT+Tab
    TEST(code_of('O', "15", '~') == 0);
    TEST(code_of('[', "1x", '~') == 0);
    TEST(code_of('[', "99999999999", '~') == 0);
}


void test_keyboard(void)
{
    test_keyboard_cursor();
    test_keyboard_function();
    test_keyboard_unknown();
}
