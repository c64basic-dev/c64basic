#include "features.h"   // IWYU pragma: keep (must come first)

#include <runtime/init.h>
#include <runtime/istream.h>
#include <runtime/keyboard.h>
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
static bool keyboard_hooked = false;   // atexit() and signals call keyboard_cooked()


// Make the terminal take lines again, and show them, as before GET
static void keyboard_cooked(void)
{
    if (keyboard_raw_fd >= 0) {
        tcsetattr(keyboard_raw_fd, TCSANOW, &keyboard_saved);
        keyboard_raw_fd = -1;
    }
}


static void keyboard_at_exit(void)
{
    keyboard_cooked();
}


// Ctrl-C and the like must not leave the terminal without echo
static void keyboard_on_signal(int sig)
{
    keyboard_cooked();
    signal(sig, SIG_DFL);
    raise(sig);
}


// Make the terminal give each key at once, without showing it
static void keyboard_raw(void)
{
    int fd = fileno(stdin);
    if (keyboard_raw_fd == fd || tcgetattr(fd, &keyboard_saved) != 0) {
        return;
    }
    if (!keyboard_hooked) {
        atexit(keyboard_at_exit);
        signal(SIGINT, keyboard_on_signal);
        signal(SIGTERM, keyboard_on_signal);
        keyboard_hooked = true;
    }
    struct termios raw = keyboard_saved;
    raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(fd, TCSANOW, &raw) == 0) {
        keyboard_raw_fd = fd;
    }
}


// Whether a byte, or the end, can be read at once
static bool keyboard_ready(void)
{
    struct pollfd poller;
    poller.fd = fileno(stdin);
    poller.events = POLLIN;
    poller.revents = 0;
    return poll(&poller, 1, 0) > 0;
}


// Read what has come into 'ahead', waiting if nothing has; 0 at the end
static long keyboard_fill(void)
{
    return (long)read(fileno(stdin), runtime.keyboard.ahead, sizeof(runtime.keyboard.ahead));
}

#else

static void keyboard_cooked(void)
{
}


static void keyboard_raw(void)
{
}


// TODO: a pipe makes GET wait on Windows; PeekNamedPipe() can tell
static bool keyboard_ready(void)
{
    return !keyboard_is_terminal() || _kbhit();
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


// The keyboard as an input device: bytes read ahead are taken first; when
// there are none, a terminal is set up for keys or for a line, and with
// istream_now nothing is read unless something has come
static int keyboard_get(void* user, istream_how how)
{
    unused(user);
    keyboard_state* kb = &runtime.keyboard;
    if (kb->ahead_pos == kb->ahead_len) {
        if (keyboard_is_terminal()) {
            if (how == istream_line) {
                keyboard_cooked();
            } else {
                keyboard_raw();
            }
        }
        if (how == istream_now && !keyboard_ready()) {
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


RT_STATIC istream std_input = { keyboard_get, NULL, ISTREAM_NONE, true };
