#include "features.h"   // IWYU pragma: keep (must come first)

#include <runtime/init.h>
#include <runtime/memory.h>
#include <runtime/ostream.h>
#include <runtime/petscii.h>
#include <runtime/screen.h>
#include <runtime/stats.h>
#include <runtime/terminal.h>
#include <runtime/unicode.h>
#include <runtime/utf8.h>
#include <runtime/util.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
    #include <io.h>
    #include <windows.h>
    #ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
        #define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
    #endif
#else
    #include <sys/ioctl.h>
    #include <unistd.h>
#endif


// The escape sequence that turns off colours and reverse
#define SCREEN_PLAIN "\033[0m"


// What turns screen mode on and off on the terminal: the alternate screen,
// without the cursor, and back
#define SCREEN_ENTER "\033[?1049h\033[?25l"
#define SCREEN_LEAVE "\033[0m\033[?25h\033[?1049l"


// In screen mode, how many changes may be made before the clock is looked
// at, and how long they may go unshown, in ns
#define SCREEN_CHANGES  256
#define SCREEN_INTERVAL (20 * 1000 * 1000)


// The colours of the C64 when it starts: light blue text on blue, with a
// light blue border
#define SCREEN_TEXT_START       14
#define SCREEN_BACKGROUND_START 6
#define SCREEN_BORDER_START     14


// What 53272 holds for each character set, as the C64 sets it
#define SCREEN_CHARSET_UPPER    21
#define SCREEN_CHARSET_LOWER    23


// The screen code of "?", which PEEK gives for a character without a code
#define SCREEN_CODE_UNKNOWN     63


// In line mode, the ANSI colour (30-37 and 90-97) of each colour of the C64,
// so the colours follow the theme of the terminal. There are no ANSI colours
// for orange and brown, or a third grey, so some come out the same
static const unsigned char screen_ansi_colour[16] = {
    30,     // 0 black
    97,     // 1 white
    31,     // 2 red
    36,     // 3 cyan
    35,     // 4 purple
    32,     // 5 green
    34,     // 6 blue
    93,     // 7 yellow
    33,     // 8 orange
    33,     // 9 brown
    91,     // 10 light red
    90,     // 11 dark grey
    37,     // 12 grey
    92,     // 13 light green
    94,     // 14 light blue
    37,     // 15 light grey
};


// In screen mode, the colours of the C64 as red, green and blue, the
// palette of Philip "Pepto" Timmermann that the VICE emulator uses
static const unsigned char screen_rgb[16][3] = {
    { 0x00, 0x00, 0x00 },   // 0 black
    { 0xFF, 0xFF, 0xFF },   // 1 white
    { 0x68, 0x37, 0x2B },   // 2 red
    { 0x70, 0xA4, 0xB2 },   // 3 cyan
    { 0x6F, 0x3D, 0x86 },   // 4 purple
    { 0x58, 0x8D, 0x43 },   // 5 green
    { 0x35, 0x28, 0x79 },   // 6 blue
    { 0xB8, 0xC7, 0x6F },   // 7 yellow
    { 0x6F, 0x4F, 0x25 },   // 8 orange
    { 0x43, 0x39, 0x00 },   // 9 brown
    { 0x9A, 0x67, 0x59 },   // 10 light red
    { 0x44, 0x44, 0x44 },   // 11 dark grey
    { 0x6C, 0x6C, 0x6C },   // 12 grey
    { 0x9A, 0xD2, 0x84 },   // 13 light green
    { 0x6C, 0x5E, 0xB5 },   // 14 light blue
    { 0x95, 0x95, 0x95 },   // 15 light grey
};


RT_STATIC bool screen_is_terminal(void)
{
    if (runtime.screen.terminal < 0) {
#ifdef _WIN32
        runtime.screen.terminal = _isatty(_fileno(stdout)) ? 1 : 0;
        if (runtime.screen.terminal) {
            // NOTE: not tried, as Windows is not tested on its own; the
            // console mode is not set back at the end
            HANDLE console = GetStdHandle(STD_OUTPUT_HANDLE);
            DWORD mode;
            if (GetConsoleMode(console, &mode)) {
                SetConsoleMode(console, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
            }
        }
#else
        runtime.screen.terminal = isatty(fileno(stdout)) ? 1 : 0;
#endif
    }
    return runtime.screen.terminal == 1;
}


// Write 'seq' to 'out' as it is, without moving the column
static void screen_send(ostream* out, const char* seq)
{
    while (*seq) {
        out->put(out->user, *seq++);
    }
}


// Write 'num' in decimal to 'out', without moving the column
static void screen_send_number(ostream* out, unsigned num)
{
    char digits[12];
    size_t len = 0;
    do {
        digits[len++] = (char)('0' + num % 10);
        num /= 10;
    } while (num > 0);
    while (len > 0) {
        out->put(out->user, digits[--len]);
    }
}


// Write the code point 'ch' to 'out' as UTF-8, without moving the column
static void screen_send_utf8(ostream* out, codepoint ch)
{
    char bytes[UTF8_MAX_UNITS];
    size_t len = utf8_encode(bytes, ch);
    for (size_t i = 0; i < len; ++i) {
        out->put(out->user, bytes[i]);
    }
}


// Write the escape sequence that sets the graphic rendition 'param'
static void screen_rendition(ostream* out, unsigned param)
{
    screen_send(out, "\033[");
    screen_send_number(out, param);
    out->put(out->user, 'm');
    runtime.screen.styled = true;
    terminal_hook();
}


// The colour of the C64 that 'code' sets, or -1 if it sets none
static int screen_colour_of(unsigned code)
{
    switch (code) {
        case 144: return 0;
        case 5:   return 1;
        case 28:  return 2;
        case 159: return 3;
        case 156: return 4;
        case 30:  return 5;
        case 31:  return 6;
        case 158: return 7;
        case 129: return 8;
        case 149: return 9;
        case 150: return 10;
        case 151: return 11;
        case 152: return 12;
        case 153: return 13;
        case 154: return 14;
        case 155: return 15;
        default:  return -1;
    }
}


// -----------------------------------------------------------------------------
//  Screen mode


// The size of the terminal into runtime.screen, unless already known
static void screen_measure(void)
{
    screen_state* scr = &runtime.screen;
    if (scr->rows > 0) {
        return;
    }
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
        scr->rows    = info.srWindow.Bottom - info.srWindow.Top + 1;
        scr->columns = info.srWindow.Right - info.srWindow.Left + 1;
    }
#else
    struct winsize size;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0) {
        scr->rows    = size.ws_row;
        scr->columns = size.ws_col;
    }
#endif
}


// Whether the terminal can show the screen of the C64. If not, it is said
// once, on standard error
static bool screen_fits(void)
{
    screen_state* scr = &runtime.screen;
    screen_measure();
    if (scr->rows >= SCREEN_ROWS && scr->columns >= SCREEN_COLUMNS) {
        return true;
    }
    if (!scr->too_small) {
        scr->too_small = true;
        oprint(&std_error, "The terminal is $N by $N, smaller than the 40 by 25 of the C64, "
               "so the program writes lines to it\n", (size_t)scr->columns, (size_t)scr->rows);
    }
    return false;
}


// The PETSCII code of the screen code 'code', without reverse
static unsigned char screen_petscii(unsigned code)
{
    code &= 0x7Fu;
    if (code < 0x20u) {
        return (unsigned char)(code + 0x40u);
    }
    if (code < 0x40u) {
        return (unsigned char)code;
    }
    if (code < 0x60u) {
        return (unsigned char)(code + 0x20u);
    }
    return (unsigned char)(code + 0x40u);
}


// The character of the screen code 'code', without reverse, in 'set'
static codepoint screen_char_of(petscii_charset set, unsigned code)
{
    return petscii_unicode(set, screen_petscii(code));
}


// The screen code, 0 to 127, of 'ch' in 'set', or -1 if it has none
// PERF: anything but ASCII is looked for in the whole set
static int screen_code_of(petscii_charset set, codepoint ch)
{
    if (ch >= 0x20u && ch < 0x40u) {
        return (int)ch;
    }
    if (set == petscii_upper_graphics && ch >= 'A' && ch <= 'Z') {
        return (int)(ch - 0x40u);
    }
    if (set == petscii_lower_upper && ch >= 'a' && ch <= 'z') {
        return (int)(ch - 0x60u);
    }
    if (set == petscii_lower_upper && ch >= 'A' && ch <= 'Z') {
        return (int)ch;
    }
    for (unsigned code = 0; code < 0x80u; ++code) {
        if (screen_char_of(set, code) == ch) {
            return (int)code;
        }
    }
    return -1;
}


// The number of characters on the screen
#define SCREEN_CELLS (SCREEN_ROWS * SCREEN_COLUMNS)


// The screen memory, a screen code for each character, and the colour
// memory, a colour for each
#define SCREEN_CODES    (runtime.memory.ram + MEMORY_SCREEN)
#define SCREEN_COLOURS  (runtime.memory.io + (MEMORY_COLOURS & (MEMORY_BANK_SIZE - 1)))


// The screen code of a space, which an empty character holds
#define SCREEN_SPACE    32


// The colour of text, which is in the memory, as on the C64
#define SCREEN_TEXT     ((unsigned char)(runtime.memory.ram[MEMORY_TEXT_COLOUR] & 0x0Fu))


// Set the colour of text
static void screen_set_text(unsigned colour)
{
    runtime.memory.ram[MEMORY_TEXT_COLOUR] = (unsigned char)colour;
}


// Whether {RVON} is in effect, which is in the memory, as on the C64
static bool screen_reversed(void)
{
    return runtime.memory.ram[MEMORY_REVERSE] != 0;
}


// Set reverse on or off; on, 199 is 18, the code of {RVON}, as on the C64
static void screen_set_reverse(bool on)
{
    runtime.memory.ram[MEMORY_REVERSE] = on ? 18 : 0;
}


// Whether 'row' goes on with the logical line of the row above. As on the
// C64, the table of the rows is in the memory: for each, the high byte of
// its address in the screen memory, with bit 7 set if it starts a line
static bool screen_linked(int row)
{
    return (runtime.memory.ram[MEMORY_LINE_LINKS + row] & 0x80u) == 0;
}


// Make 'row' go on with the line above, or start one
static void screen_link(int row, bool linked)
{
    unsigned high = (MEMORY_SCREEN + (unsigned)row * SCREEN_COLUMNS) >> 8;
    runtime.memory.ram[MEMORY_LINE_LINKS + row] = (unsigned char)(linked ? high : high | 0x80u);
}


// Move the links of 'rows' rows from 'from' to 'to', as with their rows
static void screen_move_links(int to, int from, int rows)
{
    bool links[SCREEN_ROWS];
    for (int i = 0; i < rows; ++i) {
        links[i] = screen_linked(from + i);
    }
    for (int i = 0; i < rows; ++i) {
        screen_link(to + i, links[i]);
    }
}


RT_STATIC codepoint screen_char_at(int row, int col)
{
    int at = row * SCREEN_COLUMNS + col;
    codepoint extra = runtime.screen.extra[at];
    return extra ? extra : screen_char_of(runtime.screen.charset, SCREEN_CODES[at]);
}


// Whether character 'at' is an empty one, a space not in reverse
static bool screen_empty(int at)
{
    return SCREEN_CODES[at] == SCREEN_SPACE && runtime.screen.extra[at] == 0;
}


// Character 'at' as an empty one, in the colour of text
static void screen_blank(int at)
{
    SCREEN_CODES[at] = SCREEN_SPACE;
    SCREEN_COLOURS[at] = SCREEN_TEXT;
    runtime.screen.extra[at] = 0;
}


// Character 'to' as character 'from'
static void screen_copy(int to, int from)
{
    SCREEN_CODES[to] = SCREEN_CODES[from];
    SCREEN_COLOURS[to] = SCREEN_COLOURS[from];
    runtime.screen.extra[to] = runtime.screen.extra[from];
}


// Move 'rows' rows from 'from' to 'to', which may overlap
static void screen_move_rows(int to, int from, int rows)
{
    size_t count = (size_t)(rows * SCREEN_COLUMNS);
    size_t dst = (size_t)(to * SCREEN_COLUMNS);
    size_t src = (size_t)(from * SCREEN_COLUMNS);
    memmove(SCREEN_CODES + dst, SCREEN_CODES + src, count);
    memmove(SCREEN_COLOURS + dst, SCREEN_COLOURS + src, count);
    memmove(runtime.screen.extra + dst, runtime.screen.extra + src, count * sizeof(codepoint));
}


// Row 'row' as empty, starting a logical line
static void screen_clear_row(int row)
{
    for (int col = 0; col < SCREEN_COLUMNS; ++col) {
        screen_blank(row * SCREEN_COLUMNS + col);
    }
    screen_link(row, false);
}


// The first row of the logical line that 'row' is in
static int screen_line_start(int row)
{
    return screen_linked(row) ? row - 1 : row;
}


// The number of characters in the logical line that starts in 'row'
static int screen_line_length(int row)
{
    return row + 1 < SCREEN_ROWS && screen_linked(row + 1) ? 2 * SCREEN_COLUMNS : SCREEN_COLUMNS;
}


// The column of 'out', as POS gives it: the cursor in its logical line. As
// on the C64, the cursor is also in the memory: its row at 214, and its
// column in the logical line at 211
static void screen_follow(ostream* out)
{
    screen_state* scr = &runtime.screen;
    out->column = (size_t)scr->column + (screen_linked(scr->row) ? SCREEN_COLUMNS : 0);
    runtime.memory.ram[MEMORY_CURSOR_ROW] = (unsigned char)scr->row;
    runtime.memory.ram[MEMORY_CURSOR_COLUMN] = (unsigned char)out->column;
}


// Something on the screen has changed; every so often it is shown, so a
// program that does not read the keyboard is seen as it runs
static void screen_touch(ostream* out)
{
    screen_state* scr = &runtime.screen;
    scr->dirty = true;
    if (++scr->changes >= SCREEN_CHANGES) {
        scr->changes = 0;
        if (stats_now().wall - scr->shown_at >= SCREEN_INTERVAL) {
            screen_show(out, false);
        }
    }
}


// Scroll the screen up by its first logical line, of one row or two, as the
// C64 does. The cursor and the mark move up with it
static void screen_scroll(void)
{
    screen_state* scr = &runtime.screen;
    int gone = screen_linked(1) ? 2 : 1;
    screen_move_rows(0, gone, SCREEN_ROWS - gone);
    screen_move_links(0, gone, SCREEN_ROWS - gone);
    for (int row = SCREEN_ROWS - gone; row < SCREEN_ROWS; ++row) {
        screen_clear_row(row);
    }
    screen_link(0, false);
    scr->row -= gone;
    scr->mark_row -= gone;
}


// Insert an empty row at 'row', moving those below it down; the last row
// is lost. The mark moves down with its row
static void screen_insert_row(int row)
{
    screen_state* scr = &runtime.screen;
    screen_move_rows(row + 1, row, SCREEN_ROWS - 1 - row);
    screen_move_links(row + 1, row, SCREEN_ROWS - 1 - row);
    screen_clear_row(row);
    if (scr->mark_row >= row) {
        ++scr->mark_row;
    }
}


// Move the cursor down a row, scrolling at the bottom
static void screen_down(void)
{
    screen_state* scr = &runtime.screen;
    if (scr->row == SCREEN_ROWS - 1) {
        screen_scroll();
    }
    ++scr->row;
}


// The cursor has gone past the end of its row. The next row goes on with
// the logical line if it already does. A line of one row becomes two, which
// inserts an empty row below it, as on the C64; a line of two rows is full,
// and the next row starts a new one
static void screen_wrap(void)
{
    screen_state* scr = &runtime.screen;
    int row = scr->row;
    scr->column = 0;
    if (row + 1 < SCREEN_ROWS && screen_linked(row + 1)) {
        scr->row = row + 1;
    } else if (screen_linked(row)) {
        screen_down();
    } else {
        if (row == SCREEN_ROWS - 1) {
            screen_scroll();
            row = scr->row;
        }
        screen_insert_row(row + 1);
        screen_link(row + 1, true);
        scr->row = row + 1;
    }
}


// The character 'ch' at the cursor, which moves on. It goes into the screen
// memory as its screen code in the character set. One that has none there
// gets its code in the other set, as a lower case letter in upper case and
// graphics, or that of "?", and is kept as it is, to be shown
static void screen_put(ostream* out, codepoint ch)
{
    screen_state* scr = &runtime.screen;
    int at = scr->row * SCREEN_COLUMNS + scr->column;
    int code = screen_code_of(scr->charset, ch);
    scr->extra[at] = 0;
    if (code < 0) {
        petscii_charset other = scr->charset == petscii_upper_graphics ? petscii_lower_upper
                                                                       : petscii_upper_graphics;
        code = screen_code_of(other, ch);
        scr->extra[at] = ch;
        if (code < 0) {
            code = SCREEN_CODE_UNKNOWN;
        }
    }
    SCREEN_CODES[at] = (unsigned char)(code | (screen_reversed() ? 0x80 : 0));
    SCREEN_COLOURS[at] = SCREEN_TEXT;
    if (++scr->column == SCREEN_COLUMNS) {
        screen_wrap();
    }
    screen_follow(out);
    screen_touch(out);
}


// The character at position 'pos' of the logical line that starts in 'row'
static int screen_line_at(int row, int pos)
{
    return row * SCREEN_COLUMNS + pos;
}


// DEL: the character left of the cursor goes, and the rest of the logical
// line moves left
static void screen_delete(void)
{
    screen_state* scr = &runtime.screen;
    int start = screen_line_start(scr->row);
    int pos = (scr->row - start) * SCREEN_COLUMNS + scr->column;
    if (pos == 0) {
        return;
    }
    int len = screen_line_length(start);
    for (int i = pos; i < len; ++i) {
        screen_copy(screen_line_at(start, i - 1), screen_line_at(start, i));
    }
    screen_blank(screen_line_at(start, len - 1));
    --pos;
    scr->row = start + pos / SCREEN_COLUMNS;
    scr->column = pos % SCREEN_COLUMNS;
}


// INST: a space at the cursor, and the rest of the logical line moves right.
// A line of one row that is full becomes two; one of two rows that is full
// does not change
static void screen_insert(void)
{
    screen_state* scr = &runtime.screen;
    int start = screen_line_start(scr->row);
    int pos = (scr->row - start) * SCREEN_COLUMNS + scr->column;
    int len = screen_line_length(start);
    if (!screen_empty(screen_line_at(start, len - 1))) {
        if (len == 2 * SCREEN_COLUMNS) {
            return;
        }
        if (start == SCREEN_ROWS - 1) {
            screen_scroll();
            start = scr->row;
        }
        screen_insert_row(start + 1);
        screen_link(start + 1, true);
        len = 2 * SCREEN_COLUMNS;
    }
    for (int i = len - 1; i > pos; --i) {
        screen_copy(screen_line_at(start, i), screen_line_at(start, i - 1));
    }
    screen_blank(screen_line_at(start, pos));
}


// Clear the screen, and the cursor to the top left
static void screen_clear(void)
{
    screen_state* scr = &runtime.screen;
    for (int row = 0; row < SCREEN_ROWS; ++row) {
        screen_clear_row(row);
    }
    scr->row = 0;
    scr->column = 0;
}


RT_STATIC void screen_init(void)
{
    screen_state* scr = &runtime.screen;
    scr->terminal = -1;
    scr->colour = -1;
    screen_set_text(SCREEN_TEXT_START);
    scr->background = SCREEN_BACKGROUND_START;
    scr->border = SCREEN_BORDER_START;
    scr->charset = petscii_upper_graphics;
    scr->charset_reg = SCREEN_CHARSET_UPPER;
    screen_clear();
}


// Turn screen mode on for 'out'. The screen is cleared, and the colour set
// in line mode, if any, is the colour of text
static void screen_enter(ostream* out)
{
    screen_state* scr = &runtime.screen;
    scr->full = true;
    out->screen = OSTREAM_FULL;
    if (scr->colour >= 0) {
        screen_set_text((unsigned char)scr->colour);
    }
    scr->top = (scr->rows - SCREEN_ROWS) / 2;
    scr->left = (scr->columns - SCREEN_COLUMNS) / 2;
    scr->shown_valid = false;
    scr->cursor_on = false;
    scr->need = 0;
    screen_clear();
    if (scr->styled) {
        screen_send(out, SCREEN_PLAIN);
    }
    screen_send(out, SCREEN_ENTER);
    scr->styled = true;
    terminal_hook();
}


// Use the character set 'set', as 53272 or {SWLC} and {SWUC} choose it.
// What is on the screen is shown in it, as on the C64, as the screen memory
// holds the codes
static void screen_charset(ostream* out, petscii_charset set)
{
    screen_state* scr = &runtime.screen;
    scr->charset_reg = set == petscii_lower_upper ? SCREEN_CHARSET_LOWER : SCREEN_CHARSET_UPPER;
    if (set != scr->charset) {
        scr->charset = set;
        screen_touch(out);
    }
}


// A control code in screen mode, as the C64 carries it out
static void screen_control_full(ostream* out, unsigned code)
{
    screen_state* scr = &runtime.screen;
    int colour = screen_colour_of(code);
    if (colour >= 0) {
        screen_set_text((unsigned char)colour);
        return;
    }
    switch (code) {
        case 10:        // LF, which the runtime ends lines with
        case 13:        // RETURN
        case 141: {     // SHIFT+RETURN
            int row = scr->row;
            if (row + 1 < SCREEN_ROWS && screen_linked(row + 1)) {
                scr->row = row + 1;
            }
            screen_down();
            scr->column = 0;
            screen_set_reverse(false);
            break;
        }
        case 18:        // RVON
            screen_set_reverse(true);
            break;
        case 146:       // RVOF
            screen_set_reverse(false);
            break;
        case 147:       // CLR
            screen_clear();
            break;
        case 19:        // HOME
            scr->row = 0;
            scr->column = 0;
            break;
        case 145:       // UP
            if (scr->row > 0) {
                --scr->row;
            }
            break;
        case 17:        // DOWN
            screen_down();
            break;
        case 29:        // RGHT
            if (++scr->column == SCREEN_COLUMNS) {
                scr->column = 0;
                screen_down();
            }
            break;
        case 157:       // LEFT
            if (scr->column > 0) {
                --scr->column;
            } else if (scr->row > 0) {
                --scr->row;
                scr->column = SCREEN_COLUMNS - 1;
            }
            break;
        case 20:        // DEL
            screen_delete();
            break;
        case 148:       // INST
            screen_insert();
            break;
        case 14:        // SWLC
            screen_charset(out, petscii_lower_upper);
            return;
        case 142:       // SWUC
            screen_charset(out, petscii_upper_graphics);
            return;
        default:        // Function keys, STOP and the rest
            return;
    }
    screen_follow(out);
    screen_touch(out);
}


// -----------------------------------------------------------------------------
//  Both modes


// The control codes, as the C64 carries them out on its screen. In line
// mode, RETURN ends reverse, as on the C64, and goes to the next line, as do
// LF and SHIFT+RETURN. Cursor down scrolls at the bottom, which the ANSI
// cursor movement does not, so it is IND (ESC D)
RT_STATIC void screen_control(ostream* out, unsigned code)
{
    screen_state* scr = &runtime.screen;
    if (scr->full) {
        screen_control_full(out, code);
        return;
    }
    bool ansi = screen_is_terminal();
    if (code == 147 && ansi && screen_fits()) {
        screen_enter(out);
        screen_control_full(out, code);
        return;
    }
    int colour = screen_colour_of(code);
    if (colour >= 0) {
        scr->colour = colour;
        screen_set_text((unsigned)colour);
        if (ansi) {
            screen_rendition(out, screen_ansi_colour[colour]);
        }
        return;
    }
    switch (code) {
        case 10:        // LF
        case 13:        // RETURN
        case 141:       // SHIFT+RETURN
            if (screen_reversed() && ansi) {
                screen_rendition(out, 27);
            }
            screen_set_reverse(false);
            out->put(out->user, '\n');
            out->column = 0;
            break;
        case 18:        // RVON
            screen_set_reverse(true);
            if (ansi) {
                screen_rendition(out, 7);
            }
            break;
        case 146:       // RVOF
            screen_set_reverse(false);
            if (ansi) {
                screen_rendition(out, 27);
            }
            break;
        case 147:       // CLR
            if (ansi) {
                screen_send(out, "\033[H\033[2J");
            }
            out->column = 0;
            break;
        case 19:        // HOME
            if (ansi) {
                screen_send(out, "\033[H");
            }
            out->column = 0;
            break;
        case 145:       // UP
            if (ansi) {
                screen_send(out, "\033[A");
            }
            break;
        case 17:        // DOWN
            if (ansi) {
                screen_send(out, "\033D");
            }
            break;
        case 29:        // RGHT
            if (ansi) {
                screen_send(out, "\033[C");
            }
            ++out->column;
            break;
        case 157:       // LEFT
            if (out->column > 0) {
                if (ansi) {
                    screen_send(out, "\033[D");
                }
                --out->column;
            }
            break;
        case 20:        // DEL: the rest of the line moves left
            if (out->column > 0) {
                if (ansi) {
                    screen_send(out, "\033[D\033[P");
                }
                --out->column;
            }
            break;
        case 148:       // INST: the rest of the line moves right
            if (ansi) {
                screen_send(out, "\033[@");
            }
            break;
        case 14:        // SWLC: for POKE and PEEK of the screen memory
            screen_charset(out, petscii_lower_upper);
            break;
        case 142:       // SWUC
            screen_charset(out, petscii_upper_graphics);
            break;
        default:        // Function keys, STOP and the rest
            break;
    }
}


// A POKE to the screen turns screen mode on, on a terminal that can show it
static void screen_poked(ostream* out)
{
    if (!runtime.screen.full && screen_is_terminal() && screen_fits()) {
        screen_enter(out);
    }
}


RT_STATIC void screen_style_poked(ostream* out)
{
    screen_state* scr = &runtime.screen;
    if (scr->full) {
        return;             // Used as the next character is put
    }
    unsigned colour = SCREEN_TEXT;
    if ((int)colour != scr->colour) {
        scr->colour = (int)colour;
        if (screen_is_terminal()) {
            screen_rendition(out, screen_ansi_colour[colour]);
        }
    }
    if (screen_is_terminal()) {
        screen_rendition(out, screen_reversed() ? 7 : 27);
    }
}


RT_STATIC void screen_cursor_poked(ostream* out)
{
    screen_state* scr = &runtime.screen;
    unsigned row = runtime.memory.ram[MEMORY_CURSOR_ROW];
    unsigned column = runtime.memory.ram[MEMORY_CURSOR_COLUMN];
    if (!scr->full) {
        return;
    }
    scr->row = row < SCREEN_ROWS ? (int)row : SCREEN_ROWS - 1;
    if (column >= 2 * SCREEN_COLUMNS) {
        column = 2 * SCREEN_COLUMNS - 1;
    }
    if (column >= SCREEN_COLUMNS) {
        // The second row of the logical line, if the row has one
        int start = screen_line_start(scr->row);
        if (start + 1 < SCREEN_ROWS) {
            scr->row = start + 1;
        }
        column -= SCREEN_COLUMNS;
    }
    scr->column = (int)column;
    screen_follow(out);
    scr->dirty = true;
}


RT_STATIC void screen_poke(ostream* out, unsigned index, bool colour)
{
    screen_poked(out);
    if (!colour) {
        runtime.screen.extra[index] = 0;
    }
    screen_touch(out);
}


RT_STATIC void screen_poke_frame(ostream* out, bool border, unsigned value)
{
    screen_poked(out);
    if (border) {
        runtime.screen.border = (unsigned char)(value & 0x0Fu);
    } else {
        runtime.screen.background = (unsigned char)(value & 0x0Fu);
    }
    screen_touch(out);
}


RT_STATIC void screen_poke_charset(ostream* out, unsigned value)
{
    screen_charset(out, (value & 2u) ? petscii_lower_upper : petscii_upper_graphics);
    runtime.screen.charset_reg = (unsigned char)value;
}


RT_STATIC unsigned screen_peek_frame(bool border)
{
    return 0xF0u | (border ? runtime.screen.border : runtime.screen.background);
}


RT_STATIC unsigned screen_peek_charset(void)
{
    return runtime.screen.charset_reg | 1u;
}


// In screen mode, bytes are decoded from UTF-8 into characters, which go on
// the screen, and control codes, which are carried out. A byte that does
// not fit in UTF-8 is left out
RT_STATIC void screen_byte(ostream* out, unsigned char byte)
{
    screen_state* scr = &runtime.screen;
    if (scr->need > 0) {
        if ((byte & 0xC0u) == 0x80u) {
            scr->code = (scr->code << 6) | (byte & 0x3Fu);
            if (--scr->need == 0) {
                if (scr->code >= 0x80u && scr->code <= 0x9Fu) {
                    screen_control(out, scr->code);
                } else if (codepoint_valid(scr->code)) {
                    screen_put(out, scr->code);
                }
            }
            return;
        }
        scr->need = 0;
    }
    if (byte < 0x20u) {
        screen_control(out, byte);
    } else if (byte < 0x7Fu) {
        screen_put(out, byte);
    } else if ((byte & 0xE0u) == 0xC0u) {
        scr->code = byte & 0x1Fu;
        scr->need = 1;
    } else if ((byte & 0xF0u) == 0xE0u) {
        scr->code = byte & 0x0Fu;
        scr->need = 2;
    } else if ((byte & 0xF8u) == 0xF0u) {
        scr->code = byte & 0x07u;
        scr->need = 3;
    }
}


// Move the cursor of the terminal to 'row' and 'col' of the screen
static void screen_send_move(ostream* out, int row, int col)
{
    screen_state* scr = &runtime.screen;
    screen_send(out, "\033[");
    screen_send_number(out, (unsigned)(scr->top + row + 1));
    out->put(out->user, ';');
    screen_send_number(out, (unsigned)(scr->left + col + 1));
    out->put(out->user, 'H');
}


// Set the colour of the text ('fore') or the background to the colour of the
// C64 'colour'
static void screen_send_colour(ostream* out, bool fore, unsigned colour)
{
    screen_send(out, fore ? "\033[38;2;" : "\033[48;2;");
    screen_send_number(out, screen_rgb[colour][0]);
    out->put(out->user, ';');
    screen_send_number(out, screen_rgb[colour][1]);
    out->put(out->user, ';');
    screen_send_number(out, screen_rgb[colour][2]);
    out->put(out->user, 'm');
}


// Whether two cells look the same
static bool screen_same(const screen_cell* a, const screen_cell* b)
{
    return a->ch == b->ch && a->colour == b->colour && a->reverse == b->reverse;
}


// PERF: the escape sequences are sent through 'out' a byte at a time; the
//       whole screen is about 25 kB when the colours change in every cell
RT_STATIC void screen_show(ostream* out, bool cursor)
{
    screen_state* scr = &runtime.screen;
    if (!scr->full || (!scr->dirty && scr->shown_valid && cursor == scr->cursor_on)) {
        return;
    }
    if (scr->cursor_on && !cursor) {
        screen_send(out, "\033[?25l");
        scr->cursor_on = false;
    }
    bool all = !scr->shown_valid || scr->shown_background != scr->background ||
               scr->shown_border != scr->border;
    int fore = -1;
    int back = -1;
    if (all) {
        screen_send(out, SCREEN_PLAIN);
        screen_send_colour(out, false, scr->border);
        screen_send(out, "\033[2J");
        back = scr->border;
        scr->shown_valid = true;
        scr->shown_background = scr->background;
        scr->shown_border = scr->border;
    }
    int at_row = -1;
    int at_col = -1;
    for (int row = 0; row < SCREEN_ROWS; ++row) {
        for (int col = 0; col < SCREEN_COLUMNS; ++col) {
            int at = row * SCREEN_COLUMNS + col;
            screen_cell now;
            now.ch = screen_char_at(row, col);
            now.colour = SCREEN_COLOURS[at] & 0x0Fu;
            now.reverse = SCREEN_CODES[at] >> 7;
            const screen_cell* cell = &now;
            if (!all && screen_same(cell, &scr->shown[row][col])) {
                continue;
            }
            if (row != at_row || col != at_col) {
                screen_send_move(out, row, col);
            }
            int want_fore = cell->reverse ? scr->background : cell->colour;
            int want_back = cell->reverse ? cell->colour : scr->background;
            if (want_fore != fore) {
                screen_send_colour(out, true, (unsigned)want_fore);
                fore = want_fore;
            }
            if (want_back != back) {
                screen_send_colour(out, false, (unsigned)want_back);
                back = want_back;
            }
            screen_send_utf8(out, cell->ch);
            scr->shown[row][col] = *cell;
            at_row = row;
            at_col = col + 1;
        }
    }
    if (cursor) {
        screen_send_move(out, scr->row, scr->column);
        if (!scr->cursor_on) {
            screen_send(out, "\033[?25h");
            scr->cursor_on = true;
        }
    }
    scr->dirty = false;
    scr->changes = 0;
    scr->shown_at = stats_now().wall;
    fflush(stdout);
}


// The last screen as lines, without spaces at their ends, down to the last
// row that is not empty
static void screen_send_lines(ostream* out)
{
    int last = SCREEN_ROWS - 1;
    while (last >= 0) {
        int col = 0;
        while (col < SCREEN_COLUMNS && screen_char_at(last, col) == ' ') {
            ++col;
        }
        if (col < SCREEN_COLUMNS) {
            break;
        }
        --last;
    }
    for (int row = 0; row <= last; ++row) {
        int end = SCREEN_COLUMNS;
        while (end > 0 && screen_char_at(row, end - 1) == ' ') {
            --end;
        }
        for (int col = 0; col < end; ++col) {
            screen_send_utf8(out, screen_char_at(row, col));
        }
        out->put(out->user, '\n');
    }
}


RT_STATIC void screen_finish(ostream* out)
{
    screen_state* scr = &runtime.screen;
    if (scr->full) {
        screen_show(out, false);
        screen_send(out, SCREEN_LEAVE);
        screen_send_lines(out);
        scr->full = false;
        scr->styled = false;
        out->screen = OSTREAM_SCREEN;
        out->column = 0;
    }
    if (scr->styled) {
        screen_send(out, SCREEN_PLAIN);
        scr->styled = false;
    }
    scr->colour = -1;
    screen_set_reverse(false);
}


RT_STATIC void screen_suspend(ostream* out)
{
    screen_state* scr = &runtime.screen;
    if (scr->full) {
        screen_show(out, false);
        screen_send(out, SCREEN_LEAVE);
    } else if (scr->styled) {
        screen_send(out, SCREEN_PLAIN);
    }
    scr->styled = false;
    fflush(stdout);
}


RT_STATIC void screen_resume(ostream* out)
{
    screen_state* scr = &runtime.screen;
    if (scr->full) {
        screen_send(out, SCREEN_ENTER);
        scr->styled = true;
        scr->shown_valid = false;
        scr->cursor_on = false;
        screen_show(out, false);
        return;
    }
    if (screen_is_terminal()) {
        if (scr->colour >= 0) {
            screen_rendition(out, screen_ansi_colour[scr->colour]);
        }
        if (screen_reversed()) {
            screen_rendition(out, 7);
        }
    }
    fflush(stdout);
}


RT_STATIC void screen_restore(bool in_signal)
{
    screen_state* scr = &runtime.screen;
    if (!scr->styled) {
        return;
    }
    const char* seq = scr->full ? SCREEN_LEAVE : SCREEN_PLAIN;
    size_t len = strlen(seq);
    scr->styled = false;
    scr->full = false;
    if (in_signal) {
#ifdef _WIN32
        int written = _write(1, seq, (unsigned)len);
#else
        ssize_t written = write(STDOUT_FILENO, seq, len);
#endif
        unused(written);    // Nothing more can be done
    } else {
        fputs(seq, stdout);
        fflush(stdout);
    }
}


RT_STATIC void screen_mark(void)
{
    runtime.screen.mark_row = runtime.screen.row;
    runtime.screen.mark_column = runtime.screen.column;
}


RT_STATIC bool screen_after_mark(void)
{
    const screen_state* scr = &runtime.screen;
    return scr->row * SCREEN_COLUMNS + scr->column > scr->mark_row * SCREEN_COLUMNS + scr->mark_column;
}


RT_STATIC size_t screen_marked_text(char* buf, size_t size)
{
    const screen_state* scr = &runtime.screen;
    int row = scr->mark_row;
    int col = scr->mark_column;
    if (row < 0) {
        row = 0;
        col = 0;
    }
    int start = screen_line_start(row);
    int end = start + screen_line_length(start) / SCREEN_COLUMNS;
    size_t len = 0;
    size_t kept = 0;    // Up to the last character that is not a space
    for (; row < end; ++row, col = 0) {
        for (; col < SCREEN_COLUMNS; ++col) {
            codepoint ch = screen_char_at(row, col);
            char bytes[UTF8_MAX_UNITS];
            size_t n = utf8_encode(bytes, ch);
            if (len + n > size) {
                return kept;
            }
            memcpy(buf + len, bytes, n);
            len += n;
            if (ch != ' ') {
                kept = len;
            }
        }
    }
    return kept;
}
