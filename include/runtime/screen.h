#ifndef RUNTIME_SCREEN_H
#define RUNTIME_SCREEN_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "ostream.h"
#include "petscii.h"
#include "unicode.h"
#include "util.h"


// The screen is standard output, std_output, which may be a terminal, a
// file or a pipe. It works in one of two ways:
//
// - In line mode, which is how it starts, output flows into the terminal
//   as for other programs. The control codes of the C64 that PRINT writes,
//   such as the colours and the cursor keys, are carried out with ANSI
//   escape sequences on a terminal and left out otherwise, so a file or the
//   next program in a pipe only gets the text. The column of the stream
//   follows the codes in the same way in both cases, so POS and TAB( do not
//   depend on where the output goes.
// - In screen mode, the screen is the 40 by 25 characters of the C64, kept
//   in its screen memory and colour memory (runtime/memory.h) and shown in
//   the alternate screen of the terminal, in the colours of the C64. Lines wrap at 40 into logical lines of up to 80, the screen
//   scrolls at the bottom, and the cursor moves as on the C64. What has
//   changed is drawn on the terminal before the program reads the keyboard,
//   at the end, and every so often. At the end the last screen is written
//   to the terminal as lines, so it stays, as on the C64.
//
// The first {CLR} on a terminal turns screen mode on, as a program that
// clears the screen means to use it as a screen. See doc/screen.txt


// The size of the screen of the C64
#define SCREEN_ROWS     25
#define SCREEN_COLUMNS  40


// A character as shown on the terminal: a code point, its colour of the
// C64, and whether it is in reverse
typedef struct {
    codepoint     ch;
    unsigned char colour;
    unsigned char reverse;
} screen_cell;


// The state of the screen, in runtime_globals
typedef struct {
    int  terminal;      // 1 if a terminal, 0 if not, -1 if not known
    int  colour;        // In line mode: the colour set last, or -1 for none
    bool styled;        // The terminal has been changed and must be set back

    // Screen mode
    bool full;          // The screen is in screen mode
    bool too_small;     // The terminal was too small for screen mode
    int  rows;          // The size of the terminal, 0 if not known
    int  columns;
    int  top;           // Where the screen is on the terminal, from 0
    int  left;
    codepoint extra[SCREEN_ROWS * SCREEN_COLUMNS];  // A character without a
                                // screen code that PRINT put there, or 0
    int  row;                   // The cursor, also in the memory at 214, and
    int  column;                // at 211 as its column in the logical line
    unsigned char background;
    unsigned char border;
    petscii_charset charset;    // The character set of the screen codes
    unsigned char charset_reg;  // What was set at 53272
    int  mark_row;              // Where INPUT began its line, kept up to
    int  mark_column;           // date as the screen scrolls
    codepoint code;             // The code point being decoded from UTF-8,
    int  need;                  // and how many bytes it still needs

    // What the terminal shows, so only what has changed is drawn
    screen_cell shown[SCREEN_ROWS][SCREEN_COLUMNS];
    bool shown_valid;
    unsigned char shown_background;
    unsigned char shown_border;
    bool     cursor_on;         // The cursor is shown on the terminal
    bool     dirty;             // Something has changed since it was shown
    unsigned changes;           // Changes since the clock was looked at
    uint64_t shown_at;          // When it was shown, in ns of wall time
} screen_state;


// Set up the screen as the C64 starts: line mode, the colours of the C64,
// upper case and graphics, and the screen memory empty
RT_EXTERN void screen_init(void);


// Whether the screen is a terminal, which carries out the control codes
RT_EXTERN bool screen_is_terminal(void);


// Carry out the control code 'code', a PETSCII code from 0 to 31 or 128 to
// 159, on 'out', which is the screen. What it cannot show, such as the
// function keys, is left out. On a terminal, {CLR} turns screen mode on
RT_EXTERN void screen_control(ostream* out, unsigned code);


// In screen mode, a byte of UTF-8 written to the screen 'out'
RT_EXTERN void screen_byte(ostream* out, unsigned char byte);


// In screen mode, draw on the terminal what has changed, and show the
// cursor there if 'cursor'. Does nothing in line mode
RT_EXTERN void screen_show(ostream* out, bool cursor);


// End the output to the screen 'out': in screen mode, the last screen is
// written to the terminal as lines, and line mode comes back; a colour or
// reverse set on the terminal is turned off, so it does not stay after the
// program
RT_EXTERN void screen_finish(ostream* out);


// Step aside for a command that writes to the terminal itself, SYSTEM: what
// has been written to 'out' is shown, and the terminal is set as it was
// found, out of screen mode and without colour. screen_resume() sets it back
RT_EXTERN void screen_suspend(ostream* out);


// After screen_suspend(): screen mode, which shows the whole screen again,
// or the colour and reverse in line mode
RT_EXTERN void screen_resume(ostream* out);


// Set the terminal back at the end of the program, without 'out'. In a
// signal handler, 'in_signal' writes directly, as stdio cannot be used there
RT_EXTERN void screen_restore(bool in_signal);


// Before a POKE of the screen memory, or the colour memory if 'colour', at
// character 'index', from 0 to 999. On a terminal, it turns screen mode on.
// A character that PRINT put there without a screen code is gone
RT_EXTERN void screen_poke(ostream* out, unsigned index, bool colour);


// After a POKE of the colour of text, 646, or of reverse, 199: in line mode
// on a terminal, what follows is in that colour, or reverse is turned on or
// off. In screen mode, the next character is put in them anyway
RT_EXTERN void screen_style_poked(ostream* out);


// After a POKE of the row or column of the cursor, 214 and 211: in screen
// mode, the cursor goes there. A column from 40 to 79 is in the second row
// of the logical line
RT_EXTERN void screen_cursor_poked(ostream* out);


// POKE of 'value', 0 to 255, at the border colour, 53280, if 'border', or
// the background colour, 53281. On a terminal, it turns screen mode on
RT_EXTERN void screen_poke_frame(ostream* out, bool border, unsigned value);


// POKE of 'value', 0 to 255, at 53272, which chooses the character set:
// with bit 1 set, lower and upper case, otherwise upper case and graphics.
// What is on the screen is shown in it, as on the C64
RT_EXTERN void screen_poke_charset(ostream* out, unsigned value);


// The character shown at 'row' and 'col': that of its screen code in the
// character set, or one without a screen code that PRINT put there
RT_EXTERN codepoint screen_char_at(int row, int col);


// PEEK of the border colour if 'border', or else the background colour. As
// on the C64, the high four bits are set
RT_EXTERN unsigned screen_peek_frame(bool border);


// PEEK of 53272: what was set there, with bit 0 set, as on the C64
RT_EXTERN unsigned screen_peek_charset(void);


// For INPUT in screen mode: mark where the line typed begins, the cursor
RT_EXTERN void screen_mark(void);


// For INPUT in screen mode: whether the cursor is after the mark, so it may
// move left, or delete left
RT_EXTERN bool screen_after_mark(void);


// For INPUT in screen mode: the text from the mark to the end of its
// logical line, as UTF-8 without spaces at the end, into 'buf' of 'size'
// bytes. Returns its length
RT_EXTERN size_t screen_marked_text(char* buf, size_t size);


#endif // RUNTIME_SCREEN_H
