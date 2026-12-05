#include <runtime/init.h>
#include <runtime/memory.h>
#include <runtime/ostream.h>
#include <runtime/print.h>
#include <runtime/screen.h>
#include <testing.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "test_runtime.h"


// What was written to the screen
static struct {
    size_t len;
    char   str[8192];
} shown;


static void shown_put(void* user, char ch)
{
    unused(user);
    TEST(shown.len + 1 < sizeof(shown.str));
    shown.str[shown.len++] = ch;
    shown.str[shown.len] = '\0';
}


static ostream scr = { shown_put, NULL, 0, '\n', OSTREAM_SCREEN, 0 };


// Whether 'expect' was written since the last call, which clears it
static bool shows(const char* expect)
{
    bool same = equals_zz(shown.str, expect);
    shown.len = 0;
    shown.str[0] = '\0';
    return same;
}


// A screen in line mode at column 0 that is, or is not, a terminal, which
// is too small for screen mode, in the colours and character set the C64
// starts with
static void fresh(bool terminal)
{
    screen_init();
    scr.column = 0;
    scr.held = 0;
    scr.screen = OSTREAM_SCREEN;
    runtime.screen.terminal = terminal ? 1 : 0;
    runtime.screen.colour = -1;
    runtime.screen.styled = false;
    runtime.screen.full = false;
    runtime.screen.too_small = true;
    runtime.screen.rows = 24;
    runtime.screen.columns = 80;
    shows("");
}


// A terminal of exactly 40 by 25 in screen mode, cleared by {CLR}
static void fresh_full(void)
{
    fresh(true);
    runtime.screen.too_small = false;
    runtime.screen.rows = SCREEN_ROWS;
    runtime.screen.columns = SCREEN_COLUMNS;
    oputz(&scr, "\xC2\x93");
    shows("");
}


// Whether row 'row' of the screen holds 'text', in ASCII, and then spaces
static bool row_is(int row, const char* text)
{
    for (int col = 0; col < SCREEN_COLUMNS; ++col) {
        codepoint want = *text ? (codepoint)(unsigned char)*text++ : ' ';
        if (screen_char_at(row, col) != want) {
            return false;
        }
    }
    return true;
}


// Whether the cursor is at 'row' and 'col', and POS at 'pos', also in the
// memory, at 214 and 211
static bool cursor_at(int row, int col, size_t pos)
{
    return runtime.screen.row == row && runtime.screen.column == col && scr.column == pos &&
           memory_peek(MEMORY_CURSOR_ROW) == (unsigned)row &&
           memory_peek(MEMORY_CURSOR_COLUMN) == (unsigned)pos;
}


// Whether 'row' goes on with the logical line above, as the table of rows in
// the memory says
static bool linked(int row)
{
    return (memory_peek(MEMORY_LINE_LINKS + (unsigned)row) & 0x80u) == 0;
}


// Write 'count' times 'ch'
static void repeat(char ch, int count)
{
    for (int i = 0; i < count; ++i) {
        oputc(&scr, ch);
    }
}


// The terminal carries out the codes with ANSI escape sequences
static void test_screen_terminal(void)
{
    fresh(true);
    oputz(&scr, "\xC2\x93" "A");                // {CLR}
    TEST(shows("\033[H\033[2JA"));
    TEST(scr.column == 1);
    oputz(&scr, "\x13" "\x1D\x1D" "B");         // {HOME}{RGHT}{RGHT}
    TEST(shows("\033[H\033[C\033[CB"));
    TEST(scr.column == 3);
    oputz(&scr, "\xC2\x9D" "\x14");             // {LEFT}{DEL}
    TEST(shows("\033[D\033[D\033[P"));
    TEST(scr.column == 1);
    oputz(&scr, "\xC2\x91" "\x11" "\xC2\x94");  // {UP}{DOWN}{INST}
    TEST(shows("\033[A\033D\033[@"));
    TEST(scr.column == 1);
    oputz(&scr, "\x05" "\xC2\x9A" "\x1C");      // {WHT}{LBLU}{RED}
    TEST(shows("\033[97m\033[94m\033[31m"));
    TEST(runtime.screen.colour == 2);
    oputz(&scr, "\x12" "R" "\r" "S");           // {RVON}R RETURN S
    TEST(shows("\033[7mR\033[27m\nS"));
    TEST(memory_peek(MEMORY_REVERSE) == 0);
    TEST(scr.column == 1);
    print_finish(&scr);
    TEST(shows("\n\033[0m"));
    TEST(!runtime.screen.styled);
    TEST(runtime.screen.colour == -1);
}


// Not a terminal: the codes are left out, but the column follows them
static void test_screen_text(void)
{
    fresh(false);
    oputz(&scr, "\xC2\x93" "\x05" "AB" "\xC2\x9D" "\x1D\x1D" "C\r");
    TEST(shows("ABC\n"));
    TEST(scr.column == 0);
    oputz(&scr, "\x12" "X" "\xC2\x92" "\xC2\x85" "\x0E");   // {RVON}X{RVOF}{F1}{SWLC}
    TEST(shows("X"));
    TEST(scr.column == 1);
    print_finish(&scr);
    TEST(shows("\n"));
}


// Other characters from U+0080 are written as they are, one column each
static void test_screen_text_kept(void)
{
    fresh(true);
    oputz(&scr, "\xC2\xA0" "\xC3\xA6" "\xCF\x80" "\xE2\x82\xAC");   // NBSP, æ, π, €
    TEST(shows("\xC2\xA0\xC3\xA6\xCF\x80\xE2\x82\xAC"));
    TEST(scr.column == 4);
    oputc(&scr, '\n');
    TEST(shows("\n"));
    TEST(scr.column == 0);
    oputz(&scr, "\t\a");                      // Other codes below 32 do nothing
    TEST(shows(""));
    TEST(scr.column == 0);
    oputz(&scr, "\xC2\x9D\x14");              // {LEFT}{DEL} at column 0
    TEST(shows(""));
    TEST(scr.column == 0);
    TEST(!runtime.screen.styled);
}


// {CLR} turns screen mode on, but only on a terminal that is big enough
static void test_screen_enter(void)
{
    fresh(false);
    runtime.screen.too_small = false;
    runtime.screen.rows = SCREEN_ROWS;
    runtime.screen.columns = SCREEN_COLUMNS;
    oputz(&scr, "\xC2\x93");
    TEST(!runtime.screen.full);
    fresh(true);
    oputz(&scr, "\xC2\x93");
    TEST(!runtime.screen.full);
    TEST(shows("\033[H\033[2J"));
    fresh(true);
    runtime.screen.too_small = false;
    runtime.screen.rows = SCREEN_ROWS;
    runtime.screen.columns = SCREEN_COLUMNS;
    oputz(&scr, "\x05\xC2\x93" "AB");          // {WHT}{CLR}AB
    TEST(shows("\033[97m\033[0m\033[?1049h\033[?25l"));
    TEST(runtime.screen.full);
    TEST(scr.screen == OSTREAM_FULL);
    TEST(memory_peek(MEMORY_TEXT_COLOUR) == 1);             // White, as set before
    TEST(runtime.screen.background == 6);
    TEST(row_is(0, "AB"));
    TEST(cursor_at(0, 2, 2));
}


// A line wraps at 40 into a logical line of two rows, which inserts a row
// below it; RETURN goes to the start of the next logical line
static void test_screen_wrap(void)
{
    fresh_full();
    oputz(&scr, "A\rB\x13");                  // A RETURN B {HOME}
    TEST(row_is(0, "A") && row_is(1, "B"));
    repeat('X', 41);
    TEST(row_is(0, "XXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX"));
    TEST(row_is(1, "X"));
    TEST(row_is(2, "B"));                       // Moved down
    TEST(linked(1) && !linked(2));
    TEST(cursor_at(1, 1, 41));
    oputc(&scr, '\r');
    TEST(cursor_at(2, 0, 0));
    oputz(&scr, "\x13");                       // {HOME}
    oputc(&scr, '\r');                          // From the first row of two
    TEST(cursor_at(2, 0, 0));
    oputz(&scr, "\x13");
    repeat('Y', 80);                            // The logical line is full
    TEST(cursor_at(2, 0, 0));
    TEST(row_is(2, "B"));                       // Not linked, so not moved
    TEST(!linked(2));
}


// The screen scrolls at the bottom by its first logical line; a character
// in the bottom right corner makes it scroll, as on the C64
static void test_screen_scroll(void)
{
    fresh_full();
    oputz(&scr, "TOP\rNEXT");
    repeat('\r', 23);
    TEST(cursor_at(24, 0, 0));
    oputz(&scr, "LAST\r");
    TEST(cursor_at(24, 0, 0));
    TEST(row_is(0, "NEXT"));
    TEST(row_is(23, "LAST"));
    TEST(row_is(24, ""));
    fresh_full();
    repeat('W', 41);                            // Two rows at the top
    oputz(&scr, "\x13");
    repeat('\x11', 24);                        // {DOWN} to the bottom
    oputz(&scr, "\x11");                       // and one more scrolls
    TEST(row_is(0, ""));                        // Both rows of the line went
    TEST(cursor_at(23, 0, 0));
    fresh_full();
    repeat('\x11', 24);
    repeat('\x1D', 39);                        // {RGHT} to the corner
    TEST(cursor_at(24, 39, 39));
    oputc(&scr, 'Z');
    TEST(screen_char_at(23, 39) == 'Z');
    TEST(linked(24));
    TEST(cursor_at(24, 0, 40));
}


// The cursor keys, DEL, INST and TAB( as on the C64
static void test_screen_cursor(void)
{
    fresh_full();
    oputz(&scr, "\xC2\x91");                  // {UP} at the top
    TEST(cursor_at(0, 0, 0));
    oputz(&scr, "\xC2\x9D");                  // {LEFT} at the top left
    TEST(cursor_at(0, 0, 0));
    oputz(&scr, "\x11" "\xC2\x9D");          // {DOWN}{LEFT}
    TEST(cursor_at(0, 39, 39));
    oputz(&scr, "\x13" "ABCDEF" "\xC2\x9D\xC2\x9D" "\x14");    // DEL of D
    TEST(row_is(0, "ABCEF"));
    TEST(cursor_at(0, 3, 3));
    oputz(&scr, "\xC2\x94" "D");               // INST, then D
    TEST(row_is(0, "ABCDEF"));
    oputz(&scr, "\x13");
    print_tab(&scr, 2);
    oputc(&scr, 'x');
    print_spc(&scr, 1);
    oputc(&scr, 'y');
    TEST(row_is(0, "ABxDyF"));                  // TAB( and SPC( move only
    fresh_full();
    repeat('I', 40);                            // A full row, then INST
    oputz(&scr, "\x13\xC2\x94");
    TEST(linked(1));
    TEST(row_is(0, " IIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIIII"));
    TEST(row_is(1, "I"));
}


// What is drawn on the terminal: everything the first time, then only what
// has changed, in the colours of the C64
static void test_screen_show(void)
{
    fresh_full();
    screen_show(&scr, false);
    TEST(shown.len > 0);
    shows("");
    screen_show(&scr, false);
    TEST(shows(""));                            // Nothing has changed
    oputc(&scr, 'Q');
    TEST(shows(""));                            // Not drawn yet
    screen_show(&scr, false);
    TEST(shows("\033[1;1H\033[38;2;108;94;181m\033[48;2;53;40;121mQ"));
    oputz(&scr, "\x12" "R");                   // In reverse: the colours swap
    screen_show(&scr, true);
    TEST(shows("\033[1;2H\033[38;2;53;40;121m\033[48;2;108;94;181mR\033[1;3H\033[?25h"));
    screen_show(&scr, false);
    TEST(shows("\033[?25l"));
}


// At the end, the last screen stays in the terminal as lines
static void test_screen_finish(void)
{
    fresh_full();
    oputz(&scr, "ONE\r\rTHREE");
    screen_show(&scr, false);
    shows("");
    print_finish(&scr);
    TEST(shows("\033[0m\033[?25h\033[?1049lONE\n\nTHREE\n"));
    TEST(!runtime.screen.full);
    TEST(scr.screen == OSTREAM_SCREEN);
    TEST(scr.column == 0);
}


// INPUT takes the logical line from where it began
static void test_screen_mark(void)
{
    char buf[100];
    fresh_full();
    oputz(&scr, "? ");
    screen_mark();
    TEST(!screen_after_mark());
    TEST(screen_marked_text(buf, sizeof(buf)) == 0);
    oputz(&scr, "HI \xC3\xA6  ");
    TEST(screen_after_mark());
    size_t len = screen_marked_text(buf, sizeof(buf));
    TEST(len == 5 && memcmp(buf, "HI \xC3\xA6", 5) == 0);
    repeat('Z', 40);                            // Into the second row
    len = screen_marked_text(buf, sizeof(buf));
    TEST(len == 47);
    TEST(screen_marked_text(buf, 4) == 2);      // Cut where it fits
}


// The screen memory and colours, by POKE and PEEK
static void test_screen_memory(void)
{
    fresh(false);                               // Not a terminal: line mode
    memory_poke(1024, 1);
    TEST(!runtime.screen.full);
    TEST(memory_peek(1024) == 1);               // Kept, though not shown
    TEST(screen_char_at(0, 0) == 'A');
    TEST(memory_peek(55296) == 14);             // Cleared in light blue
    fresh_full();
    oputz(&scr, "A\xC3\xA6\xCF\x80" "a@[");    // A, æ, π, a, @, [
    TEST(memory_peek(1024) == 1);
    TEST(memory_peek(1025) == 63);              // No screen code
    TEST(screen_char_at(0, 1) == 0xE6);         // but shown as it is
    TEST(memory_peek(1026) == 94);              // Pi
    TEST(memory_peek(1027) == 1);               // From the other set
    TEST(screen_char_at(0, 3) == 'a');
    TEST(memory_peek(1028) == 0);
    TEST(memory_peek(1029) == 27);
    oputz(&scr, "\x12" "B");                   // In reverse
    TEST(memory_peek(1030) == 2 + 128);
    memory_poke(1024 + 40, 0x51);               // A ball in upper case and graphics
    TEST(screen_char_at(1, 0) == 0x25CF);
    memory_poke(1024 + 41, 0x81);               // A in reverse
    TEST(screen_char_at(1, 1) == 'A' && memory_peek(1024 + 41) == 0x81);
    memory_poke(1025, 1);                       // Over æ, which goes
    TEST(screen_char_at(0, 1) == 'A');
    memory_poke(55296, 0xF2);
    TEST(memory_peek(55296) == 2);
    memory_poke(53280, 0x10);
    memory_poke(53281, 7);
    TEST(memory_peek(53280) == 0xF0);
    TEST(memory_peek(53281) == 0xF7);
    TEST(runtime.screen.background == 7);
    TEST(memory_peek(53272) == 21);
    oputz(&scr, "\x0E");                       // {SWLC}: shown in lower case
    TEST(memory_peek(53272) == 23);
    TEST(screen_char_at(0, 0) == 'a');
    TEST(screen_char_at(1, 1) == 'a');
    TEST(memory_peek(1024) == 1);               // The codes do not change
    TEST(screen_char_at(0, 3) == 'a');          // Not PETSCII: stays
    memory_poke(53272, 20);
    TEST(memory_peek(53272) == 21);
    TEST(screen_char_at(0, 0) == 'A');
    oputz(&scr, "\x0E" "x");                   // Printed in lower case
    TEST(memory_peek(1031) == 24 + 128);      // Still in reverse
    screen_init();
}


// The cursor, the colour of text, reverse and the rows of the logical
// lines are in the memory, where the KERNAL of the C64 keeps them
static void test_screen_kernal(void)
{
    fresh_full();
    memory_poke(MEMORY_CURSOR_ROW, 5);
    memory_poke(MEMORY_CURSOR_COLUMN, 10);      // POKE follows std_output, not scr
    TEST(runtime.screen.row == 5 && runtime.screen.column == 10);
    oputc(&scr, 'K');
    TEST(screen_char_at(5, 10) == 'K');
    TEST(cursor_at(5, 11, 11));
    std_output.column = 0;
    memory_poke(MEMORY_TEXT_COLOUR, 2);
    memory_poke(MEMORY_REVERSE, 1);
    oputc(&scr, 'L');
    TEST(memory_peek(MEMORY_COLOURS + 5 * 40 + 11) == 2);
    TEST(memory_peek(MEMORY_SCREEN + 5 * 40 + 11) == 12 + 128);
    oputz(&scr, "\x1E");                       // {GRN} sets 646
    TEST(memory_peek(MEMORY_TEXT_COLOUR) == 5);
    oputc(&scr, '\r');                         // RETURN ends reverse
    TEST(memory_peek(MEMORY_REVERSE) == 0);
    oputz(&scr, "\x13");
    repeat('M', 45);                            // Rows 0 and 1 are one line
    TEST(memory_peek(MEMORY_LINE_LINKS + 0) == (0x80 | 0x04));
    TEST(memory_peek(MEMORY_LINE_LINKS + 1) == 0x04);
    TEST(memory_peek(MEMORY_LINE_LINKS + 7) == (0x80 | ((1024 + 7 * 40) >> 8)));
    TEST(memory_peek(MEMORY_CURSOR_COLUMN) == 45);
    memory_poke(MEMORY_CURSOR_ROW, 0);
    memory_poke(MEMORY_CURSOR_COLUMN, 50);      // In the second row of the line
    TEST(runtime.screen.row == 1 && runtime.screen.column == 10);
    TEST(memory_peek(MEMORY_CURSOR_COLUMN) == 50);
    fresh(false);                               // In line mode, which follows
    memory_poke(MEMORY_TEXT_COLOUR, 2);         // on standard output
    TEST(runtime.screen.colour == 2);
    screen_init();
}


void test_screen(void)
{
    int terminal = runtime.screen.terminal;
    test_screen_terminal();
    test_screen_text();
    test_screen_text_kept();
    test_screen_enter();
    test_screen_wrap();
    test_screen_scroll();
    test_screen_cursor();
    test_screen_show();
    test_screen_finish();
    test_screen_mark();
    test_screen_memory();
    test_screen_kernal();
    fresh(false);
    runtime.screen.terminal = terminal;
    runtime.screen.rows = 0;
    runtime.screen.columns = 0;
    runtime.screen.too_small = false;
}
