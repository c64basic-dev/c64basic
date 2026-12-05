// ptyrun - run a program in a pseudo-terminal, type keys to it, and write
// what the terminal shows
//
// Usage: ptyrun [-s <rows>x<columns>] [-k <keyfile>] [-c] [-t <seconds>]
//               [--] <program> [<argument>...]
//        ptyrun --help
//
// The program runs with a terminal of <rows> by <columns>, 25x40 unless -s
// says otherwise, as its standard input, output and error. The keys in
// <keyfile> are typed one at a time, each when the program has written
// nothing for a while, so it has had time to ask for it. In <keyfile>, text
// is typed as it is, a new line as RETURN, and a key in braces as that key:
//
//   {RETURN} {UP} {DOWN} {LEFT} {RIGHT} {HOME} {SHIFT-HOME} {INSERT}
//   {DELETE} {BACKSPACE} {ESC} {F1} ... {F8} {CTRL-C} {CTRL-D} {LBRACE}
//   {RBRACE} {WAIT}
//
// {WAIT} waits a little longer, {LBRACE} and {RBRACE} are the braces.
//
// What the program writes is taken as a terminal such as xterm takes it, for
// the escape sequences the runtime of c64basic sends, and written to
// standard output when the program has ended:
//
//   === screen      the alternate screen as it was when the program left it,
//                   if it used it; with -c, the colours of the text and of
//                   the background follow, a character for each place
//   === terminal    the normal screen at the end, down to its last line
//                   that is not empty; with -c, its colours follow
//   === end         the exit status, and whether the terminal was left as
//                   it was found: in the normal screen, with the cursor
//                   shown and no colours
//
// An escape sequence it does not know is listed after "=== unknown". A
// program that does not end within <seconds>, 10 unless -t says otherwise,
// is killed.
//
// The output is the same for every run, so the tests of the screen compare
// it with what they expect. There are no pseudo-terminals on Windows, where
// ptyrun says so and fails.

#ifndef _WIN32
    #define _XOPEN_SOURCE 600
    #if defined(__APPLE__)
        #define _DARWIN_C_SOURCE
    #endif
#endif

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
    #include <errno.h>
    #include <fcntl.h>
    #include <signal.h>
    #include <sys/ioctl.h>
    #include <sys/select.h>
    #include <sys/time.h>
    #include <sys/types.h>
    #include <sys/wait.h>
    #include <termios.h>
    #include <time.h>
    #include <unistd.h>
#endif


// Write an error and stop
static void fail(const char* format, ...)
{
    va_list va;
    va_start(va, format);
    fputs("ptyrun: ", stderr);
    vfprintf(stderr, format, va);
    fputc('\n', stderr);
    va_end(va);
    exit(EXIT_FAILURE);
}


#ifdef _WIN32

int main(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    fail("there are no pseudo-terminals on Windows");
    return EXIT_FAILURE;
}

#else


// Write the usage and stop with 'status'
static void usage(int status)
{
    fputs("Usage: ptyrun [-s <rows>x<columns>] [-k <keyfile>] [-c] [-t <seconds>]\n"
          "              [--] <program> [<argument>...]\n"
          "Run a program in a pseudo-terminal, type the keys of <keyfile> to it, and\n"
          "write what the terminal shows when it has ended.\n",
          status == EXIT_SUCCESS ? stdout : stderr);
    exit(status);
}


//=============================================================================
//  The terminal
//=============================================================================

// A colour of the terminal: the default, one of the 16 of ANSI, or red,
// green and blue
#define COLOUR_DEFAULT  (-1)
#define COLOUR_RGB      0x1000000


// A place on the screen
typedef struct {
    uint32_t ch;
    int      fore;
    int      back;
    bool     reverse;
} cell;


// A screen of the terminal and its cursor. 'pending' is set after a
// character in the last column: the next one goes to the next line, as in
// xterm
typedef struct {
    cell* cells;
    int   row;
    int   col;
    bool  pending;
} screen;


// The terminal: its normal and alternate screen, the colours and reverse in
// use, and what the program has done to it
static struct {
    int      rows;
    int      cols;
    screen   normal;
    screen   alternate;
    screen*  shown;
    int      fore;
    int      back;
    bool     reverse;
    bool     cursor_shown;
    bool     used_alternate;
    cell*    last_alternate;    // When the program left it
    uint32_t code;              // UTF-8 being decoded
    int      need;
    char     unknown[4096];     // Sequences not known, one to a line
    size_t   unknown_len;
} term;


// The colours of the C64 that the runtime sends, so they can be written as
// the digits 0 to F
static const uint32_t c64_rgb[16] = {
    0x000000, 0xFFFFFF, 0x68372B, 0x70A4B2, 0x6F3D86, 0x588D43, 0x352879, 0xB8C76F,
    0x6F4F25, 0x433900, 0x9A6759, 0x444444, 0x6C6C6C, 0x9AD284, 0x6C5EB5, 0x959595,
};


// An empty place, in the background in use, as xterm clears
static cell blank(void)
{
    cell c;
    c.ch = ' ';
    c.fore = COLOUR_DEFAULT;
    c.back = term.back;
    c.reverse = false;
    return c;
}


// The place at 'row' and 'col' of 'scr'
static cell* at(screen* scr, int row, int col)
{
    return &scr->cells[row * term.cols + col];
}


// Clear the places from 'from' to 'to', not included, of 'scr', counted
// from the top left
static void clear_range(screen* scr, int from, int to)
{
    for (int i = from; i < to; ++i) {
        scr->cells[i] = blank();
    }
}


// Set up the terminal with 'rows' and 'cols'
static void term_init(int rows, int cols)
{
    size_t count = (size_t)rows * (size_t)cols;
    term.rows = rows;
    term.cols = cols;
    term.fore = COLOUR_DEFAULT;
    term.back = COLOUR_DEFAULT;
    term.cursor_shown = true;
    term.normal.cells = (cell*)calloc(count, sizeof(cell));
    term.alternate.cells = (cell*)calloc(count, sizeof(cell));
    term.last_alternate = (cell*)calloc(count, sizeof(cell));
    if (!term.normal.cells || !term.alternate.cells || !term.last_alternate) {
        fail("out of memory");
    }
    clear_range(&term.normal, 0, rows * cols);
    clear_range(&term.alternate, 0, rows * cols);
    term.shown = &term.normal;
}


// Note an escape sequence that is not known
static void unknown(const char* seq, size_t len)
{
    if (term.unknown_len + len + 2 < sizeof(term.unknown)) {
        memcpy(term.unknown + term.unknown_len, seq, len);
        term.unknown_len += len;
        term.unknown[term.unknown_len++] = '\n';
    }
}


// Scroll the shown screen up by a line
static void scroll_up(void)
{
    screen* scr = term.shown;
    memmove(scr->cells, scr->cells + term.cols, sizeof(cell) * (size_t)((term.rows - 1) * term.cols));
    clear_range(scr, (term.rows - 1) * term.cols, term.rows * term.cols);
}


// The cursor one line down, scrolling at the bottom
static void line_feed(void)
{
    screen* scr = term.shown;
    scr->pending = false;
    if (scr->row == term.rows - 1) {
        scroll_up();
    } else {
        ++scr->row;
    }
}


// A character at the cursor
static void put(uint32_t ch)
{
    screen* scr = term.shown;
    if (scr->pending) {
        scr->col = 0;
        line_feed();
    }
    cell* c = at(scr, scr->row, scr->col);
    c->ch = ch;
    c->fore = term.fore;
    c->back = term.back;
    c->reverse = term.reverse;
    if (scr->col == term.cols - 1) {
        scr->pending = true;
    } else {
        ++scr->col;
    }
}


// Clamp 'value' to 'low' to 'high'
static int clamp(int value, int low, int high)
{
    return value < low ? low : value > high ? high : value;
}


// SGR: the colours and reverse, from 'params' of 'count'
static void rendition(const int* params, int count)
{
    if (count == 0) {
        term.fore = term.back = COLOUR_DEFAULT;
        term.reverse = false;
        return;
    }
    for (int i = 0; i < count; ++i) {
        int p = params[i];
        if (p == 0) {
            term.fore = term.back = COLOUR_DEFAULT;
            term.reverse = false;
        } else if (p == 7) {
            term.reverse = true;
        } else if (p == 27) {
            term.reverse = false;
        } else if ((p >= 30 && p <= 37) || (p >= 90 && p <= 97)) {
            term.fore = p;
        } else if ((p >= 40 && p <= 47) || (p >= 100 && p <= 107)) {
            term.back = p;
        } else if (p == 39) {
            term.fore = COLOUR_DEFAULT;
        } else if (p == 49) {
            term.back = COLOUR_DEFAULT;
        } else if ((p == 38 || p == 48) && i + 4 < count && params[i + 1] == 2) {
            int rgb = COLOUR_RGB | (params[i + 2] << 16) | (params[i + 3] << 8) | params[i + 4];
            if (p == 38) {
                term.fore = rgb;
            } else {
                term.back = rgb;
            }
            i += 4;
        }
    }
}


// Switch to the alternate screen, which is cleared, or back to the normal
static void alternate(bool on)
{
    if (on && term.shown != &term.alternate) {
        term.used_alternate = true;
        term.alternate.row = term.normal.row;
        term.alternate.col = term.normal.col;
        term.alternate.pending = false;
        term.shown = &term.alternate;
        clear_range(&term.alternate, 0, term.rows * term.cols);
    } else if (!on && term.shown == &term.alternate) {
        memcpy(term.last_alternate, term.alternate.cells,
               sizeof(cell) * (size_t)(term.rows * term.cols));
        term.shown = &term.normal;
    }
}


// A control sequence, ESC [, with its private mark '?' or not, its
// parameters and its final character
static void control(bool private_mode, const int* params, int count, char final,
                    const char* seq, size_t len)
{
    screen* scr = term.shown;
    int n = count > 0 && params[0] > 0 ? params[0] : 1;
    if (private_mode) {
        if ((final == 'h' || final == 'l') && count == 1 && params[0] == 1049) {
            alternate(final == 'h');
        } else if ((final == 'h' || final == 'l') && count == 1 && params[0] == 25) {
            term.cursor_shown = final == 'h';
        } else {
            unknown(seq, len);
        }
        return;
    }
    int pos = scr->row * term.cols + scr->col;
    int line_end = (scr->row + 1) * term.cols;
    switch (final) {
        case 'H':
            scr->row = clamp(n - 1, 0, term.rows - 1);
            scr->col = clamp(count > 1 && params[1] > 0 ? params[1] - 1 : 0, 0, term.cols - 1);
            scr->pending = false;
            break;
        case 'A':
            scr->row = clamp(scr->row - n, 0, term.rows - 1);
            scr->pending = false;
            break;
        case 'B':
            scr->row = clamp(scr->row + n, 0, term.rows - 1);
            scr->pending = false;
            break;
        case 'C':
            scr->col = clamp(scr->col + n, 0, term.cols - 1);
            scr->pending = false;
            break;
        case 'D':
            scr->col = clamp(scr->col - n, 0, term.cols - 1);
            scr->pending = false;
            break;
        case 'J':
            if (count > 0 && params[0] == 2) {
                clear_range(scr, 0, term.rows * term.cols);
            } else {
                unknown(seq, len);
            }
            break;
        case 'P':
            n = clamp(n, 0, line_end - pos);
            memmove(scr->cells + pos, scr->cells + pos + n, sizeof(cell) * (size_t)(line_end - pos - n));
            clear_range(scr, line_end - n, line_end);
            break;
        case '@':
            n = clamp(n, 0, line_end - pos);
            memmove(scr->cells + pos + n, scr->cells + pos, sizeof(cell) * (size_t)(line_end - pos - n));
            clear_range(scr, pos, pos + n);
            break;
        case 'm':
            rendition(params, count);
            break;
        default:
            unknown(seq, len);
            break;
    }
}


// What the program writes, 'len' bytes of 'data', which may end in the
// middle of an escape sequence, which is kept until the rest comes
static void feed(const unsigned char* data, size_t len)
{
    static char seq[64];
    static size_t seq_len;
    for (size_t i = 0; i < len; ++i) {
        unsigned char byte = data[i];
        if (seq_len > 0) {
            if (seq_len < sizeof(seq)) {
                seq[seq_len++] = (char)byte;
            }
            if (seq_len == 2) {
                if (byte == '[') {
                    continue;
                }
                if (byte == 'D') {
                    line_feed();
                } else {
                    unknown(seq, seq_len);
                }
                seq_len = 0;
                continue;
            }
            if (byte >= 0x40 && byte <= 0x7E) {
                bool private_mode = seq[2] == '?';
                int params[16];
                int count = 0;
                int value = -1;
                for (size_t j = private_mode ? 3 : 2; j + 1 < seq_len; ++j) {
                    if (seq[j] >= '0' && seq[j] <= '9') {
                        value = (value < 0 ? 0 : value * 10) + (seq[j] - '0');
                    } else if (seq[j] == ';' && count < 16) {
                        params[count++] = value < 0 ? 0 : value;
                        value = -1;
                    }
                }
                if (value >= 0 && count < 16) {
                    params[count++] = value;
                }
                control(private_mode, params, count, (char)byte, seq, seq_len);
                seq_len = 0;
            }
            continue;
        }
        if (term.need > 0) {
            if ((byte & 0xC0) == 0x80) {
                term.code = (term.code << 6) | (byte & 0x3Fu);
                if (--term.need == 0) {
                    put(term.code);
                }
                continue;
            }
            term.need = 0;
        }
        if (byte == 0x1B) {
            seq[0] = (char)byte;
            seq_len = 1;
        } else if (byte == '\r') {
            term.shown->col = 0;
            term.shown->pending = false;
        } else if (byte == '\n') {
            line_feed();
        } else if (byte == '\b') {
            if (term.shown->col > 0) {
                --term.shown->col;
            }
            term.shown->pending = false;
        } else if (byte < 0x20 || byte == 0x7F) {
            // Other control characters show nothing
        } else if (byte < 0x80) {
            put(byte);
        } else if ((byte & 0xE0) == 0xC0) {
            term.code = byte & 0x1Fu;
            term.need = 1;
        } else if ((byte & 0xF0) == 0xE0) {
            term.code = byte & 0x0Fu;
            term.need = 2;
        } else if ((byte & 0xF8) == 0xF0) {
            term.code = byte & 0x07u;
            term.need = 3;
        }
    }
}


//=============================================================================
//  Output
//=============================================================================

// Write 'ch' as UTF-8
static void write_utf8(uint32_t ch)
{
    if (ch < 0x80) {
        putchar((int)ch);
    } else if (ch < 0x800) {
        putchar((int)(0xC0 | (ch >> 6)));
        putchar((int)(0x80 | (ch & 0x3F)));
    } else if (ch < 0x10000) {
        putchar((int)(0xE0 | (ch >> 12)));
        putchar((int)(0x80 | ((ch >> 6) & 0x3F)));
        putchar((int)(0x80 | (ch & 0x3F)));
    } else {
        putchar((int)(0xF0 | (ch >> 18)));
        putchar((int)(0x80 | ((ch >> 12) & 0x3F)));
        putchar((int)(0x80 | ((ch >> 6) & 0x3F)));
        putchar((int)(0x80 | (ch & 0x3F)));
    }
}


// Whether row 'row' of 'cells' is all spaces
static bool row_empty(const cell* cells, int row)
{
    for (int col = 0; col < term.cols; ++col) {
        if (cells[row * term.cols + col].ch != ' ') {
            return false;
        }
    }
    return true;
}


// Write the text of 'cells', 'rows' of them, without spaces at the end of
// a line
static void write_text(const cell* cells, int rows)
{
    for (int row = 0; row < rows; ++row) {
        int end = term.cols;
        while (end > 0 && cells[row * term.cols + end - 1].ch == ' ') {
            --end;
        }
        for (int col = 0; col < end; ++col) {
            write_utf8(cells[row * term.cols + col].ch);
        }
        putchar('\n');
    }
}


// A colour as one character: '.' for the default, 0 to F for the colours
// of the C64, a to h for the ANSI colours 30 to 37 (or 40 to 47), and i to
// p for 90 to 97 (or 100 to 107), '?' for others
static char colour_char(int colour)
{
    if (colour == COLOUR_DEFAULT) {
        return '.';
    }
    if (colour & COLOUR_RGB) {
        for (int i = 0; i < 16; ++i) {
            if ((uint32_t)(colour & 0xFFFFFF) == c64_rgb[i]) {
                return "0123456789ABCDEF"[i];
            }
        }
        return '?';
    }
    if (colour >= 30 && colour <= 37) {
        return (char)('a' + colour - 30);
    }
    if (colour >= 90 && colour <= 97) {
        return (char)('i' + colour - 90);
    }
    if (colour >= 40 && colour <= 47) {
        return (char)('a' + colour - 40);
    }
    if (colour >= 100 && colour <= 107) {
        return (char)('i' + colour - 100);
    }
    return '?';
}


// Write the colours of 'rows' of 'cells' as seen, the text and then the
// background, with reverse swapping them
static void write_colours(const cell* cells, int rows)
{
    for (int pass = 0; pass < 2; ++pass) {
        for (int row = 0; row < rows; ++row) {
            for (int col = 0; col < term.cols; ++col) {
                const cell* c = &cells[row * term.cols + col];
                bool fore = (pass == 0) != c->reverse;
                putchar(colour_char(fore ? c->fore : c->back));
            }
            putchar('\n');
        }
        if (pass == 0) {
            putchar('\n');
        }
    }
}


// Write what the terminal shows, and how the program ended
static void report(const char* ended, bool colours)
{
    if (term.used_alternate) {
        if (term.shown == &term.alternate) {
            memcpy(term.last_alternate, term.alternate.cells,
                   sizeof(cell) * (size_t)(term.rows * term.cols));
        }
        puts("=== screen");
        write_text(term.last_alternate, term.rows);
        if (colours) {
            puts("=== colours");
            write_colours(term.last_alternate, term.rows);
        }
    }
    puts("=== terminal");
    int rows = term.rows;
    while (rows > 0 && row_empty(term.normal.cells, rows - 1)) {
        --rows;
    }
    write_text(term.normal.cells, rows);
    if (colours && rows > 0) {
        puts("=== terminal colours");
        write_colours(term.normal.cells, rows);
    }
    if (term.unknown_len > 0) {
        puts("=== unknown");
        for (size_t i = 0; i < term.unknown_len; ++i) {
            unsigned char ch = (unsigned char)term.unknown[i];
            if (ch == 0x1B) {
                fputs("ESC", stdout);
            } else {
                putchar(ch);
            }
        }
    }
    printf("=== end: %s", ended);
    if (term.shown == &term.alternate) {
        fputs(", left in the alternate screen", stdout);
    }
    if (!term.cursor_shown) {
        fputs(", left without the cursor", stdout);
    }
    if (term.fore != COLOUR_DEFAULT || term.back != COLOUR_DEFAULT || term.reverse) {
        fputs(", left in colour", stdout);
    }
    putchar('\n');
}


//=============================================================================
//  Keys
//=============================================================================

// A key in braces and what the terminal sends for it
typedef struct {
    const char* name;
    const char* sends;
} key_name;


static const key_name key_names[] = {
    { "RETURN",     "\r" },
    { "UP",         "\033[A" },
    { "DOWN",       "\033[B" },
    { "RIGHT",      "\033[C" },
    { "LEFT",       "\033[D" },
    { "HOME",       "\033[H" },
    { "SHIFT-HOME", "\033[1;2H" },
    { "INSERT",     "\033[2~" },
    { "DELETE",     "\033[3~" },
    { "BACKSPACE",  "\177" },
    { "ESC",        "\033" },
    { "F1",         "\033OP" },
    { "F2",         "\033OQ" },
    { "F3",         "\033OR" },
    { "F4",         "\033OS" },
    { "F5",         "\033[15~" },
    { "F6",         "\033[17~" },
    { "F7",         "\033[18~" },
    { "F8",         "\033[19~" },
    { "CTRL-C",     "\003" },
    { "CTRL-D",     "\004" },
    { "LBRACE",     "{" },
    { "RBRACE",     "}" },
    { "WAIT",       "" },
};


// The keys of a key file, each what the terminal sends for it, as strings
// one after the other
typedef struct {
    char** keys;
    size_t count;
} key_list;


// Add 'sends' of 'len' bytes to 'list'
static void add_key(key_list* list, const char* sends, size_t len)
{
    char** keys = (char**)realloc(list->keys, sizeof(char*) * (list->count + 1));
    char* copy = (char*)malloc(len + 1);
    if (!keys || !copy) {
        fail("out of memory");
    }
    memcpy(copy, sends, len);
    copy[len] = '\0';
    list->keys = keys;
    list->keys[list->count++] = copy;
}


// Read the keys of the file at 'path'
static key_list read_keys(const char* path)
{
    key_list list = { NULL, 0 };
    FILE* file = fopen(path, "rb");
    if (!file) {
        fail("cannot open %s: %s", path, strerror(errno));
    }
    int ch;
    while ((ch = fgetc(file)) != EOF) {
        if (ch == '\n') {
            add_key(&list, "\r", 1);
        } else if (ch == '\r') {
            // CR LF is a new line too
        } else if (ch == '{') {
            char name[32];
            size_t len = 0;
            while ((ch = fgetc(file)) != EOF && ch != '}' && len + 1 < sizeof(name)) {
                name[len++] = (char)ch;
            }
            name[len] = '\0';
            size_t i = 0;
            while (i < sizeof(key_names) / sizeof(key_names[0]) && strcmp(key_names[i].name, name) != 0) {
                ++i;
            }
            if (ch != '}' || i == sizeof(key_names) / sizeof(key_names[0])) {
                fail("%s: no key {%s}", path, name);
            }
            add_key(&list, key_names[i].sends, strlen(key_names[i].sends));
        } else {
            // A character of UTF-8, with its continuation bytes
            char bytes[4];
            size_t len = 0;
            bytes[len++] = (char)ch;
            int more = (ch & 0xE0) == 0xC0 ? 1 : (ch & 0xF0) == 0xE0 ? 2 : (ch & 0xF8) == 0xF0 ? 3 : 0;
            while (more-- > 0 && (ch = fgetc(file)) != EOF) {
                bytes[len++] = (char)ch;
            }
            add_key(&list, bytes, len);
        }
    }
    fclose(file);
    return list;
}


//=============================================================================
//  Running
//=============================================================================

// How long the program must be quiet before the next key, and {WAIT}, in ms
#define QUIET_MS    60
#define WAIT_MS     300


// Milliseconds on a clock that does not go back
static long long now_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (long long)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}


// Read what the program writes from 'master' for up to 'ms', or until it
// has written nothing for QUIET_MS if 'quiet'. Returns false when the
// program has closed the terminal
static bool take_output(int master, long long ms, bool quiet)
{
    long long end = now_ms() + ms;
    long long last = now_ms();
    for (;;) {
        long long now = now_ms();
        if (now >= end || (quiet && now - last >= QUIET_MS)) {
            return true;
        }
        long long left = quiet && last + QUIET_MS < end ? last + QUIET_MS - now : end - now;
        struct timeval tv;
        tv.tv_sec = (time_t)(left / 1000);
        tv.tv_usec = (suseconds_t)((left % 1000) * 1000);
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(master, &fds);
        int ready = select(master + 1, &fds, NULL, NULL, &tv);
        if (ready < 0 && errno == EINTR) {
            continue;
        }
        if (ready <= 0) {
            continue;
        }
        unsigned char buf[4096];
        ssize_t got = read(master, buf, sizeof(buf));
        if (got <= 0) {
            return false;
        }
        feed(buf, (size_t)got);
        last = now_ms();
    }
}


int main(int argc, char* argv[])
{
    int rows = 25;
    int cols = 40;
    const char* key_path = NULL;
    bool colours = false;
    long seconds = 10;
    int arg = 1;
    for (; arg < argc && argv[arg][0] == '-'; ++arg) {
        const char* opt = argv[arg];
        if (strcmp(opt, "--") == 0) {
            ++arg;
            break;
        } else if (strcmp(opt, "--help") == 0) {
            usage(EXIT_SUCCESS);
        } else if (strcmp(opt, "-c") == 0) {
            colours = true;
        } else if (strcmp(opt, "-s") == 0 && arg + 1 < argc) {
            if (sscanf(argv[++arg], "%dx%d", &rows, &cols) != 2 || rows < 1 || cols < 1 ||
                rows > 500 || cols > 500) {
                fail("bad size %s, which must be <rows>x<columns>", argv[arg]);
            }
        } else if (strcmp(opt, "-k") == 0 && arg + 1 < argc) {
            key_path = argv[++arg];
        } else if (strcmp(opt, "-t") == 0 && arg + 1 < argc) {
            seconds = strtol(argv[++arg], NULL, 10);
            if (seconds < 1) {
                fail("bad time %s", argv[arg]);
            }
        } else {
            usage(EXIT_FAILURE);
        }
    }
    if (arg >= argc) {
        usage(EXIT_FAILURE);
    }
    key_list keys = { NULL, 0 };
    if (key_path) {
        keys = read_keys(key_path);
    }
    term_init(rows, cols);

    int master = posix_openpt(O_RDWR | O_NOCTTY);
    if (master < 0 || grantpt(master) != 0 || unlockpt(master) != 0) {
        fail("cannot open a pseudo-terminal: %s", strerror(errno));
    }
    const char* slave_name = ptsname(master);
    if (!slave_name) {
        fail("cannot name the pseudo-terminal: %s", strerror(errno));
    }
    struct winsize size;
    memset(&size, 0, sizeof(size));
    size.ws_row = (unsigned short)rows;
    size.ws_col = (unsigned short)cols;
    ioctl(master, TIOCSWINSZ, &size);
    fflush(stdout);

    pid_t child = fork();
    if (child < 0) {
        fail("cannot start %s: %s", argv[arg], strerror(errno));
    }
    if (child == 0) {
        setsid();
        int slave = open(slave_name, O_RDWR);
        if (slave < 0) {
            _exit(127);
        }
#ifdef TIOCSCTTY
        ioctl(slave, TIOCSCTTY, 0);
#endif
        dup2(slave, 0);
        dup2(slave, 1);
        dup2(slave, 2);
        if (slave > 2) {
            close(slave);
        }
        close(master);
        execv(argv[arg], argv + arg);
        _exit(127);
    }

    long long deadline = now_ms() + seconds * 1000;
    bool open_pty = take_output(master, 2000, true);
    for (size_t i = 0; open_pty && i < keys.count && now_ms() < deadline; ++i) {
        size_t len = strlen(keys.keys[i]);
        if (len == 0) {
            open_pty = take_output(master, WAIT_MS, false);
            continue;
        }
        if (write(master, keys.keys[i], len) != (ssize_t)len) {
            break;
        }
        open_pty = take_output(master, 2000, true);
    }

    // Wait for the program to end, reading what it writes meanwhile
    int status = 0;
    bool ended = false;
    while (!ended) {
        pid_t done = waitpid(child, &status, WNOHANG);
        if (done == child) {
            ended = true;
        } else if (now_ms() >= deadline) {
            kill(child, SIGKILL);
            waitpid(child, &status, 0);
            break;
        }
        if (open_pty) {
            open_pty = take_output(master, ended ? 100 : 20, ended);
        } else if (!ended) {
            struct timespec pause = { 0, 10 * 1000 * 1000 };
            nanosleep(&pause, NULL);
        }
    }
    close(master);

    char how[64];
    if (!ended) {
        snprintf(how, sizeof(how), "killed after %ld seconds", seconds);
    } else if (WIFEXITED(status)) {
        snprintf(how, sizeof(how), "exit %d", WEXITSTATUS(status));
    } else if (WIFSIGNALED(status)) {
        snprintf(how, sizeof(how), "signal %d", WTERMSIG(status));
    } else {
        snprintf(how, sizeof(how), "ended");
    }
    report(how, colours);
    return EXIT_SUCCESS;
}

#endif
