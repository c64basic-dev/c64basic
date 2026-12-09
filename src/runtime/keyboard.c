#include "features.h"   // IWYU pragma: keep (must come first)

#include <runtime/chars.h>
#include <runtime/clock.h>
#include <runtime/init.h>
#include <runtime/istream.h>
#include <runtime/keyboard.h>
#include <runtime/memory.h>
#include <runtime/ostream.h>
#include <runtime/petscii.h>
#include <runtime/screen.h>
#include <runtime/terminal.h>
#include <runtime/types.h>
#include <runtime/utf8.h>
#include <runtime/util.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
    #include <conio.h>
    #include <io.h>
    #include <windows.h>
#else
    #include <poll.h>
    #include <termios.h>
    #include <unistd.h>
#endif


RT_STATIC bool keyboard_is_terminal(void)
{
    if (runtime.keyboard.terminal < 0) {
#ifdef _WIN32
        runtime.keyboard.terminal = _isatty(_fileno(stdin)) ? 1 : 0;
#else
        runtime.keyboard.terminal = isatty(fileno(stdin)) ? 1 : 0;
#endif
    }
    return runtime.keyboard.terminal == 1;
}


#ifndef _WIN32

// The terminal as it was before GET made it give each key at once, without
// showing it, and whether it does now. Kept here, not in runtime_globals,
// as struct termios is not for every system
static struct termios keyboard_saved;
static int keyboard_raw_fd = -1;       // The terminal, while it gives keys


// Make the terminal take lines again, and show them, as before GET
RT_STATIC void keyboard_restore(void)
{
    if (keyboard_raw_fd >= 0) {
        tcsetattr(keyboard_raw_fd, TCSANOW, &keyboard_saved);
        keyboard_raw_fd = -1;
    }
}


// Make the terminal give each key at once, without showing it
static void keyboard_raw(void)
{
    int fd = fileno(stdin);
    if (keyboard_raw_fd == fd || tcgetattr(fd, &keyboard_saved) != 0) {
        return;
    }
    terminal_hook();
    struct termios raw = keyboard_saved;
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(fd, TCSANOW, &raw) == 0) {
        keyboard_raw_fd = fd;
    }
}


// Whether a byte, or the end, can be read, waiting at most 'wait_ms' for
// one to come
static bool keyboard_ready(int wait_ms)
{
    struct pollfd poller;
    poller.fd = fileno(stdin);
    poller.events = POLLIN;
    poller.revents = 0;
    return poll(&poller, 1, wait_ms) > 0;
}


// Read what has come into 'ahead', waiting if nothing has; 0 at the end
static long keyboard_fill(void)
{
    return (long)read(fileno(stdin), runtime.keyboard.ahead, sizeof(runtime.keyboard.ahead));
}

#else

RT_STATIC void keyboard_restore(void)
{
}


static void keyboard_raw(void)
{
}


// Whether a byte, or the end, can be read, waiting at most 'wait_ms' for
// one to come. A pipe says how much it holds; a file is always ready
static bool keyboard_ready(int wait_ms)
{
    if (keyboard_is_terminal()) {
        return _kbhit() != 0;
    }
    HANDLE in = (HANDLE)_get_osfhandle(_fileno(stdin));
    if (in == INVALID_HANDLE_VALUE || GetFileType(in) != FILE_TYPE_PIPE) {
        return true;
    }
    DWORD start = GetTickCount();
    for (;;) {
        DWORD bytes = 0;
        // Fails when the other end is closed: the end, which a read gives
        if (!PeekNamedPipe(in, NULL, 0, NULL, &bytes, NULL) || bytes > 0) {
            return true;
        }
        if (GetTickCount() - start >= (DWORD)wait_ms) {
            return false;
        }
        Sleep(1);
    }
}


// A terminal gives one key at a time, without showing it
static long keyboard_fill(void)
{
    if (keyboard_is_terminal()) {
        runtime.keyboard.ahead[0] = (unsigned char)_getch();
        return 1;
    }
    return (long)_read(_fileno(stdin), runtime.keyboard.ahead,
                       (unsigned)sizeof(runtime.keyboard.ahead));
}

#endif


// How long istream_now waits for a pipe that has nothing yet. A program
// that loops on GET until the input ends would otherwise keep a processor
// busy while the program before it in the pipe works. A terminal is not
// waited for, as a game calls GET in its main loop
#define KEYBOARD_PIPE_WAIT_MS 1


// How long the rest of an escape sequence may take after ESC. A terminal
// sends a whole sequence at once, so if nothing comes, ESC was typed alone
#define KEYBOARD_ESCAPE_WAIT_MS 25


// What keyboard_key() gives when a sequence was not a key of the C64
#define KEYBOARD_NO_KEY (-3)


// The next byte typed or read: one read ahead, or else what is read, waiting
// at most 'wait_ms' for it to come, or for ever if negative. ISTREAM_NONE if
// nothing came, ISTREAM_END at the end
static int keyboard_next(int wait_ms)
{
    keyboard_state* kb = &runtime.keyboard;
    if (kb->ahead_pos == kb->ahead_len) {
        if (wait_ms >= 0 && !keyboard_ready(wait_ms)) {
            return ISTREAM_NONE;
        }
        long got = keyboard_fill();
        kb->ahead_pos = 0;
        kb->ahead_len = got > 0 ? (size_t)got : 0;
        if (got <= 0) {
            return ISTREAM_END;
        }
    }
    return kb->ahead[kb->ahead_pos++];
}


// Put the character 'ch' in kb->key, as its UTF-8, and give its first byte
static int keyboard_put_char(codepoint ch)
{
    keyboard_state* kb = &runtime.keyboard;
    kb->key_pos = 0;
    kb->key_len = utf8_encode((char*)kb->key, ch);
    return kb->key[kb->key_pos++];
}


// Put 'code', a control code of the C64, in kb->key, as its UTF-8, and give
// its first byte
static int keyboard_put_code(unsigned code)
{
    return keyboard_put_char(code);
}


// The first key of the keyboard buffer in the memory, which is taken out of
// it, as UTF-8 in kb->key. Its first byte is given
static int keyboard_from_buffer(void)
{
    unsigned char* ram = runtime.memory.ram;
    unsigned char code = ram[MEMORY_KEY_BUFFER];
    memmove(ram + MEMORY_KEY_BUFFER, ram + MEMORY_KEY_BUFFER + 1, MEMORY_KEY_BUFFER_SIZE - 1);
    --ram[MEMORY_KEYS];
    return keyboard_put_char(petscii_unicode(runtime.screen.charset, code));
}


// Drop what has been typed in a terminal and not yet taken
static void keyboard_drop(void)
{
    keyboard_state* kb = &runtime.keyboard;
    kb->ahead_pos = kb->ahead_len;
    kb->key_pos = kb->key_len;
#ifdef _WIN32
    while (_kbhit()) {
        (void)_getch();
    }
#else
    tcflush(fileno(stdin), TCIFLUSH);
#endif
}


RT_STATIC void keyboard_keys_poked(void)
{
    unsigned char* keys = &runtime.memory.ram[MEMORY_KEYS];
    if (*keys > MEMORY_KEY_BUFFER_SIZE) {
        *keys = MEMORY_KEY_BUFFER_SIZE;
    }
    if (*keys == 0 && keyboard_is_terminal()) {
        keyboard_drop();
    }
}


RT_STATIC unsigned keyboard_escape_code(char intro, char_range params, char final)
{
    bool shift = params.len >= 2 && params.str[params.len - 2] == ';' &&
                 params.str[params.len - 1] == '2';
    switch (final) {
        case 'A': return 145;                       // UP
        case 'B': return 17;                        // DOWN
        case 'C': return 29;                        // RGHT
        case 'D': return 157;                       // LEFT
        case 'H': return shift ? 147 : 19;          // CLR with SHIFT, HOME
        case 'P': return 133;                       // F1
        case 'Q': return 137;                       // F2
        case 'R': return 134;                       // F3
        case 'S': return 138;                       // F4
        case '~':
            break;
        default:
            return 0;
    }
    if (intro != '[') {
        return 0;
    }
    // The number before any ';', as in "15~" or "15;2~"
    unsigned num = 0;
    for (size_t i = 0; i < params.len && params.str[i] != ';'; ++i) {
        if (params.str[i] < '0' || params.str[i] > '9' || num > 100) {
            return 0;
        }
        num = num * 10 + (unsigned)(params.str[i] - '0');
    }
    switch (num) {
        case 1:  return shift ? 147 : 19;           // Home
        case 7:  return shift ? 147 : 19;           // Home
        case 2:  return 148;                        // Insert: INST
        case 11: return 133;                        // F1
        case 12: return 137;                        // F2
        case 13: return 134;                        // F3
        case 14: return 138;                        // F4
        case 15: return 135;                        // F5
        case 17: return 139;                        // F6
        case 18: return 136;                        // F7
        case 19: return 140;                        // F8
        default: return 0;
    }
}


#ifndef _WIN32

// ESC from a terminal: a key, such as a cursor key, that the terminal sends
// as an escape sequence, which becomes the code of the C64. ESC typed alone
// is CHR$(27); a sequence for a key the C64 does not have is no key
static int keyboard_key(void)
{
    keyboard_state* kb = &runtime.keyboard;
    int intro = keyboard_next(KEYBOARD_ESCAPE_WAIT_MS);
    if (intro != '[' && intro != 'O') {
        if (intro >= 0) {
            --kb->ahead_pos;        // Not a sequence: ESC, and then the key
        }
        return 0x1B;
    }
    char params[16];
    size_t len = 0;
    for (;;) {
        int ch = keyboard_next(KEYBOARD_ESCAPE_WAIT_MS);
        if (ch < 0) {
            return KEYBOARD_NO_KEY;
        }
        if (ch >= 0x40 && ch <= 0x7E) {
            unsigned code = keyboard_escape_code((char)intro, range_n(params, len), (char)ch);
            return code ? keyboard_put_code(code) : KEYBOARD_NO_KEY;
        }
        if (ch >= 0x30 && ch <= 0x3F && len < sizeof(params)) {
            params[len++] = (char)ch;
        }
    }
}

#else

// The console gives 0 or 0xE0 before the scan code of a cursor or function
// key.
// NOTE: not tried; Windows is not tested on its own (etc/unsupported.txt)
static int keyboard_key(void)
{
    int scan = keyboard_next(-1);
    unsigned code = 0;
    switch (scan) {
        case 72: code = 145; break;     // Up
        case 80: code = 17;  break;     // Down
        case 77: code = 29;  break;     // Right
        case 75: code = 157; break;     // Left
        case 71: code = 19;  break;     // Home
        case 82: code = 148; break;     // Insert
        case 59: code = 133; break;     // F1
        case 60: code = 137; break;     // F2
        case 61: code = 134; break;     // F3
        case 62: code = 138; break;     // F4
        case 63: code = 135; break;     // F5
        case 64: code = 139; break;     // F6
        case 65: code = 136; break;     // F7
        case 66: code = 140; break;     // F8
        default: break;
    }
    return code ? keyboard_put_code(code) : KEYBOARD_NO_KEY;
}

#endif


// Whether 'ch' from a terminal begins a key that keyboard_key() turns into
// a code of the C64
static bool keyboard_starts_key(int ch)
{
#ifdef _WIN32
    return ch == 0 || ch == 0xE0;
#else
    return ch == 0x1B;
#endif
}


static int keyboard_get(void* user, istream_how how);
static int keyboard_typed(istream_how how);


// The next byte of a key whose first byte has been taken: the rest of a key
// turned into a code of the C64, or what is typed or read
static int keyboard_more(void)
{
    keyboard_state* kb = &runtime.keyboard;
    if (kb->key_pos < kb->key_len) {
        return kb->key[kb->key_pos++];
    }
    return keyboard_typed(istream_wait);
}


// The key whose first byte is 'ch', as a code point, into 'key', with RETURN
// as 13 and the key that deletes backwards as DEL, 20. Returns false at the
// end of the input
static bool keyboard_decode(int ch, codepoint* key)
{
    codepoint code = (codepoint)ch;
    int more = 0;
    if ((ch & 0xE0) == 0xC0) {
        code = (codepoint)ch & 0x1Fu;
        more = 1;
    } else if ((ch & 0xF0) == 0xE0) {
        code = (codepoint)ch & 0x0Fu;
        more = 2;
    } else if ((ch & 0xF8) == 0xF0) {
        code = (codepoint)ch & 0x07u;
        more = 3;
    }
    for (; more > 0; --more) {
        ch = keyboard_more();
        if (ch < 0) {
            return false;
        }
        code = (code << 6) | ((codepoint)ch & 0x3Fu);
    }
    if (code == '\n' || code == '\r') {
        code = 13;
    } else if (code == 127 || code == 8) {
        code = 20;
    }
    *key = code;
    return true;
}


// A key typed, as a code point, into 'key', as keyboard_decode() gives it.
// Returns false at the end of the input
static bool keyboard_read_key(codepoint* key)
{
    int ch = keyboard_get(NULL, istream_wait);
    return ch >= 0 && keyboard_decode(ch, key);
}


// The PETSCII code of 'key' in the character set in use, or -1 if it has
// none: the code that keyboard_from_buffer() turns back into 'key'
static int keyboard_petscii(codepoint key)
{
    for (unsigned code = 0; code < 256; ++code) {
        if (petscii_unicode(runtime.screen.charset, (unsigned char)code) == key) {
            return (int)code;
        }
    }
    return -1;
}


// How long a key is held after it was typed, in jiffies: a little longer
// than a terminal waits before it repeats a key held down
#define KEYBOARD_HELD_JIFFIES 42


// The number of 'key' in the keyboard of the C64, as 197 has it, or 64 if
// it has none. A shifted key has the number of the key, as "!" that of 1
static unsigned keyboard_matrix(codepoint key)
{
    // From " " to "_", by their keys; 64 for none
    static const unsigned char ascii[] = {
        60, 56, 59,  8, 11, 16, 19, 24, 27, 32, 49, 40, 47, 43, 44, 55,    //  !"#$%&'()*+,-./
        35, 56, 59,  8, 11, 16, 19, 24, 27, 32, 45, 50, 47, 53, 44, 55,    // 0123456789:;<=>?
        46, 10, 28, 20, 18, 14, 21, 26, 29, 33, 34, 37, 42, 36, 39, 38,    // @ABCDEFGHIJKLMNO
        41, 62, 17, 13, 22, 30, 31,  9, 23, 25, 12, 45, 48, 50, 54, 57,    // PQRSTUVWXYZ[\]^_
    };
    if (key >= 'a' && key <= 'z') {
        key -= 'a' - 'A';
    }
    if (key >= ' ' && key <= '_') {
        return ascii[key - ' '];
    }
    switch (key) {
        case 20: case 148:   return 0;     // DEL, INST
        case 13:             return 1;     // RETURN
        case 29: case 157:   return 2;     // Cursor right and left
        case 136: case 140:  return 3;     // F7, F8
        case 133: case 137:  return 4;     // F1, F2
        case 134: case 138:  return 5;     // F3, F4
        case 135: case 139:  return 6;     // F5, F6
        case 17: case 145:   return 7;     // Cursor down and up
        case 0xA3:           return 48;    // Pound
        case 19: case 147:   return 51;    // HOME, CLR
        case 0x2191:         return 54;    // Up arrow
        case 0x03C0:         return 54;    // Pi, shifted up arrow
        case 0x2190:         return 57;    // Left arrow
        default:             return 64;
    }
}


// Move keys typed, or read, and not yet taken into the keyboard buffer, as
// keyboard_tick(), keeping the last as the key held. With 'drop', take them
// all, and drop those for which there is no room. Returns false at the end
// of the input
static bool keyboard_take(bool drop)
{
    keyboard_state* kb = &runtime.keyboard;
    unsigned char* ram = runtime.memory.ram;
    while ((drop || ram[MEMORY_KEYS] < MEMORY_KEY_BUFFER_SIZE) && kb->key_pos == kb->key_len) {
        int ch = keyboard_typed(istream_now);
        if (ch == ISTREAM_NONE) {
            return true;
        }
        codepoint key;
        if (ch < 0 || !keyboard_decode(ch, &key)) {
            return false;
        }
        kb->held = (unsigned char)keyboard_matrix(key);
        kb->held_at = clock_jiffies();
        int code = keyboard_petscii(key);
        if (code >= 0 && ram[MEMORY_KEYS] < MEMORY_KEY_BUFFER_SIZE) {
            ram[MEMORY_KEY_BUFFER + ram[MEMORY_KEYS]++] = (unsigned char)code;
        }
    }
    return true;
}


RT_STATIC bool keyboard_tick(void)
{
    return keyboard_take(false);
}


RT_STATIC unsigned keyboard_held(void)
{
    keyboard_state* kb = &runtime.keyboard;
    keyboard_take(true);
    uint64_t now = clock_jiffies();
    // TI$ may set the clock back
    if (kb->held_at > now || now - kb->held_at >= KEYBOARD_HELD_JIFFIES) {
        kb->held = 64;
    }
    return kb->held;
}


// In screen mode, a line for INPUT is typed on the screen, as with the
// screen editor of the C64: keys are written at the cursor, over what is
// there, DEL and the cursor keys left and right edit, and RETURN takes the
// logical line from where the cursor was when INPUT began. Ctrl-D before
// anything is typed ends the input. The line, with a newline, goes into
// 'ahead', and its first byte is given, or ISTREAM_END
static int keyboard_edit_line(void)
{
    keyboard_state* kb = &runtime.keyboard;
    keyboard_raw();
    screen_mark();
    for (;;) {
        screen_show(&std_output, true);
        codepoint key;
        if (!keyboard_read_key(&key)) {
            screen_show(&std_output, false);
            return ISTREAM_END;
        }
        if (key == 13) {
            break;
        }
        if (key == 4) {
            char probe[4];
            if (!screen_after_mark() && screen_marked_text(probe, sizeof(probe)) == 0) {
                screen_show(&std_output, false);
                return ISTREAM_END;
            }
        } else if (key == 20 || key == 157) {
            if (screen_after_mark()) {
                screen_control(&std_output, key);
            }
        } else if (key == 29 || key == 148) {
            screen_control(&std_output, key);
        } else if (key >= 0x20u && key != 0x7Fu && (key < 0x80u || key > 0x9Fu)) {
            char bytes[UTF8_MAX_UNITS];
            size_t len = utf8_encode(bytes, key);
            oputr(&std_output, range_n(bytes, len));
        }
    }
    size_t len = screen_marked_text((char*)kb->ahead, sizeof(kb->ahead) - 1);
    kb->ahead[len++] = '\n';
    kb->ahead_pos = 0;
    kb->ahead_len = len;
    oputc(&std_output, '\r');
    screen_show(&std_output, false);
    return kb->ahead[kb->ahead_pos++];
}


// The keyboard as an input device: the rest of a key turned into a code of
// the C64 is taken first, then bytes read ahead; when there are none, a
// terminal is set up for keys or for a line, and with istream_now nothing
// is read unless something has come, at once from a terminal, or within
// KEYBOARD_PIPE_WAIT_MS from a pipe. From a terminal, a to z become A to Z,
// as the C64 gives capitals for keys without SHIFT, unless --keep-case;
// and keys sent as escape sequences become the codes of the C64 for GET. In
// screen mode, the screen is shown before the keyboard is read, and INPUT
// types its line on it
static int keyboard_get(void* user, istream_how how)
{
    unused(user);
    keyboard_state* kb = &runtime.keyboard;
    if (kb->key_pos < kb->key_len) {
        return kb->key[kb->key_pos++];
    }
    bool terminal = keyboard_is_terminal();
    if (how == istream_line && terminal && runtime.screen.full && kb->ahead_pos == kb->ahead_len) {
        return keyboard_edit_line();
    }
    if (runtime.memory.ram[MEMORY_KEYS] > 0) {
        return keyboard_from_buffer();
    }
    return keyboard_typed(how);
}


// The first byte of the next key typed, or of what is read, after the
// keyboard buffer: from a terminal set up for keys or for a line, and with
// istream_now only if something has come. See keyboard_get()
static int keyboard_typed(istream_how how)
{
    keyboard_state* kb = &runtime.keyboard;
    bool terminal = keyboard_is_terminal();
    for (;;) {
        if (kb->ahead_pos == kb->ahead_len && terminal) {
            screen_show(&std_output, false);
            if (how == istream_line) {
                keyboard_restore();
            } else {
                keyboard_raw();
            }
        }
        int wait_ms = how != istream_now ? -1 : terminal ? 0 : KEYBOARD_PIPE_WAIT_MS;
        int ch = keyboard_next(wait_ms);
        if (ch < 0 || !terminal) {
            return ch;
        }
        if (ch >= 'a' && ch <= 'z' && !kb->keep_case) {
            return ch - 'a' + 'A';
        }
        if (how == istream_line || !keyboard_starts_key(ch)) {
            return ch;
        }
        ch = keyboard_key();
        if (ch != KEYBOARD_NO_KEY) {
            return ch;
        }
        if (how == istream_now) {
            return ISTREAM_NONE;
        }
    }
}


RT_STATIC istream std_input = { keyboard_get, NULL, ISTREAM_NONE, true };
