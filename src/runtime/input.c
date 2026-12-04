#include "features.h"   // IWYU pragma: keep (must come first)

#include <runtime/alloc.h>
#include <runtime/bstring.h>
#include <runtime/chars.h>
#include <runtime/init.h>
#include <runtime/input.h>
#include <runtime/types.h>
#include <runtime/util.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef _WIN32
    #include <conio.h>
    #include <io.h>
#else
    #include <poll.h>
    #include <signal.h>
    #include <termios.h>
    #include <unistd.h>
#endif


// The C64's codes for RETURN and DEL, which GET gives for the keys
#define INPUT_RETURN 13
#define INPUT_DEL    20


// What input_byte() gives when nothing has come yet, and at the end
#define INPUT_NONE  (-2)
#define INPUT_END   (-1)


// Where keys come from
static FILE* input_source(void)
{
    return runtime.input.source ? runtime.input.source : stdin;
}


RT_STATIC void input_from(FILE* in)
{
    runtime.input.source = in;
    runtime.input.terminal = -1;
    runtime.input.ahead_len = 0;
    runtime.input.ahead_pos = 0;
}


// Whether the source is a terminal
static bool input_terminal(void)
{
    if (runtime.input.terminal < 0) {
#ifdef _WIN32
        runtime.input.terminal = _isatty(_fileno(input_source())) ? 1 : 0;
#else
        runtime.input.terminal = isatty(fileno(input_source())) ? 1 : 0;
#endif
    }
    return runtime.input.terminal == 1;
}


RT_STATIC bool input_echo(void)
{
    return !input_terminal();
}


#ifndef _WIN32

// The terminal as it was before GET made it give each key at once, without
// showing it, and whether it does now. Kept here, not in runtime_globals,
// as struct termios is not for every system
static struct termios input_saved;
static int input_raw_fd = -1;       // The terminal, while it gives keys
static bool input_hooked = false;   // atexit() and signals call input_cooked()


// Make the terminal take lines again, and show them, as before GET
static void input_cooked(void)
{
    if (input_raw_fd >= 0) {
        tcsetattr(input_raw_fd, TCSANOW, &input_saved);
        input_raw_fd = -1;
    }
}


static void input_at_exit(void)
{
    input_cooked();
}


// Ctrl-C and the like must not leave the terminal without echo
static void input_on_signal(int sig)
{
    input_cooked();
    signal(sig, SIG_DFL);
    raise(sig);
}


// Make the terminal give each key at once, without showing it
static void input_raw(void)
{
    int fd = fileno(input_source());
    if (input_raw_fd == fd || tcgetattr(fd, &input_saved) != 0) {
        return;
    }
    if (!input_hooked) {
        atexit(input_at_exit);
        signal(SIGINT, input_on_signal);
        signal(SIGTERM, input_on_signal);
        input_hooked = true;
    }
    struct termios raw = input_saved;
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(fd, TCSANOW, &raw) == 0) {
        input_raw_fd = fd;
    }
}


// Whether a byte, or the end, can be read at once
static bool input_ready(void)
{
    struct pollfd poller;
    poller.fd = fileno(input_source());
    poller.events = POLLIN;
    poller.revents = 0;
    return poll(&poller, 1, 0) > 0;
}


// Read what has come into 'ahead', waiting if nothing has; 0 at the end
static long input_fill(void)
{
    return (long)read(fileno(input_source()), runtime.input.ahead, sizeof(runtime.input.ahead));
}

#else

static void input_cooked(void)
{
}


static void input_raw(void)
{
}


// TODO: a pipe makes GET wait on Windows; PeekNamedPipe() can tell
static bool input_ready(void)
{
    return !input_terminal() || _kbhit();
}


// A terminal gives one key at a time, without showing it
static long input_fill(void)
{
    if (input_terminal()) {
        runtime.input.ahead[0] = (unsigned char)_getch();
        return 1;
    }
    return (long)_read(_fileno(input_source()), runtime.input.ahead,
                       (unsigned)sizeof(runtime.input.ahead));
}

#endif


// The next byte of the input, or INPUT_END at its end. With 'wait' false,
// INPUT_NONE if none has come yet
static int input_byte(bool wait)
{
    input_state* in = &runtime.input;
    if (in->ahead_pos == in->ahead_len) {
        if (!wait && !input_ready()) {
            return INPUT_NONE;
        }
        long got = input_fill();
        in->ahead_pos = 0;
        in->ahead_len = got > 0 ? (size_t)got : 0;
        if (got <= 0) {
            return INPUT_END;
        }
    }
    return in->ahead[in->ahead_pos++];
}


// Take a LF after a CR, if it has come
static void input_skip_lf(void)
{
    input_state* in = &runtime.input;
    int ch = input_byte(false);
    if (ch >= 0 && ch != '\n') {
        --in->ahead_pos;    // input_byte() has just put it there
    }
}


// Add 'ch' to the line
static void input_put(input_state* in, char ch)
{
    if (in->len + 1 >= in->cap) {
        in->cap = in->cap < 64 ? 64 : in->cap * 2;
        in->text = (char*)xrealloc(in->text, in->cap);
    }
    in->text[in->len++] = ch;
}


RT_STATIC bool input_read(void)
{
    input_cooked();
    input_state* line = &runtime.input;
    line->len = 0;
    line->pos = 0;
    line->fresh = true;
    line->done = false;
    line->extra = false;
    int ch = input_byte(true);
    if (ch == INPUT_END) {
        input_put(line, '\0');
        line->len = 0;
        return false;
    }
    while (ch != INPUT_END && ch != '\n' && ch != '\r') {
        input_put(line, (char)ch);
        ch = input_byte(true);
    }
    if (ch == '\r') {
        input_skip_lf();
    }
    while (line->len > 0 && line->text[line->len - 1] == ' ') {
        --line->len;
    }
    input_put(line, '\0');
    --line->len;
    return true;
}


// How many bytes follow 'lead' in UTF-8
static int input_continuations(int lead)
{
    return (lead & 0xE0) == 0xC0 ? 1 : (lead & 0xF0) == 0xE0 ? 2 : (lead & 0xF8) == 0xF0 ? 3 : 0;
}


RT_STATIC bool input_key(bstring* key)
{
    *key = NULL;
    bool terminal = input_terminal();
    if (terminal) {
        input_raw();
    }
    int ch = input_byte(false);
    if (ch == INPUT_NONE) {
        return true;
    }
    if (ch == INPUT_END) {
        return false;
    }
    if (ch == '\r') {
        input_skip_lf();
    }
    if (ch == '\n' || ch == '\r') {
        ch = INPUT_RETURN;
    } else if (ch == 127 || ch == 8) {
        ch = INPUT_DEL;
    }
    char bytes[4];
    size_t len = 0;
    bytes[len++] = (char)ch;
    for (int n = input_continuations(ch); n > 0; --n) {
        int next = input_byte(true);
        if (next < 0) {
            break;
        }
        bytes[len++] = (char)next;
    }
    *key = bstr_from_utf8_lenient(range_n(bytes, len));
    return true;
}


// Skip spaces in the line from 'pos'
static size_t input_skip_spaces(const input_state* in, size_t pos)
{
    while (pos < in->len && in->text[pos] == ' ') {
        ++pos;
    }
    return pos;
}


// 'text' without the spaces at its end
static char_range input_trim(char_range text)
{
    while (text.len > 0 && text.str[text.len - 1] == ' ') {
        --text.len;
    }
    return text;
}


// Take the next field into 'field', which is 'quoted' or not
static input_result input_take(char_range* field, bool* quoted)
{
    input_state* in = &runtime.input;
    if (in->done) {
        return input_more;
    }
    size_t pos = input_skip_spaces(in, in->pos);
    if (pos == in->len && !in->fresh) {
        in->pos = pos;
        in->done = true;
        in->extra = false;
        return input_more;
    }
    in->fresh = false;
    *quoted = pos < in->len && in->text[pos] == '"';
    if (*quoted) {
        size_t begin = pos + 1;
        size_t end = begin;
        while (end < in->len && in->text[end] != '"') {
            ++end;
        }
        *field = range_n(in->text + begin, end - begin);
        pos = input_skip_spaces(in, end < in->len ? end + 1 : end);
        if (pos < in->len && in->text[pos] != ',' && in->text[pos] != ':') {
            size_t after = pos;
            while (after < in->len && in->text[after] != ',' && in->text[after] != ':') {
                ++after;
            }
            in->problem = input_after_quote;
            in->bad = input_trim(range_n(in->text + pos, after - pos));
            return input_redo;
        }
    } else {
        size_t end = pos;
        while (end < in->len && in->text[end] != ',' && in->text[end] != ':') {
            ++end;
        }
        *field = range_n(in->text + pos, end - pos);
        pos = end;
    }
    in->end = pos;
    if (pos == in->len) {
        in->done = true;
        in->extra = false;
    } else if (in->text[pos] == ':') {
        in->done = true;
        in->extra = true;
    } else {
        ++pos;      // ','
    }
    in->pos = pos;
    return input_ok;
}


RT_STATIC input_result input_string(bstring* value)
{
    char_range field;
    bool quoted;
    input_result result = input_take(&field, &quoted);
    if (result == input_ok) {
        *value = bstr_from_utf8_lenient(field);
    }
    return result;
}


RT_STATIC input_result input_number(floating* value)
{
    char_range field;
    bool quoted;
    input_result result = input_take(&field, &quoted);
    if (result == input_ok && quoted) {
        runtime.input.problem = input_quoted_number;
        result = input_redo;
    } else if (result == input_ok && !text_val(field, value)) {
        runtime.input.problem = input_not_number;
        runtime.input.bad = input_trim(field);
        result = input_redo;
    }
    return result;
}


RT_STATIC bool input_extra(char_range* rest)
{
    const input_state* in = &runtime.input;
    *rest = range_n(in->text + in->end, in->len - in->end);
    return !in->done || in->extra;
}
