#include <runtime/keyboard.h>
#include <runtime/screen.h>
#include <runtime/terminal.h>
#include <runtime/util.h>
#include <signal.h>
#include <stdbool.h>
#include <stdlib.h>


// Whether atexit() and the signals have been set up. Kept here, not in
// runtime_globals, as it belongs to the process, not to a run of a program
static bool terminal_hooked = false;


static void terminal_at_exit(void)
{
    keyboard_restore();
    screen_restore(false);
}


// Ctrl-C and the like must not leave the terminal without echo or in colour
static void terminal_on_signal(int sig)
{
    keyboard_restore();
    screen_restore(true);
    signal(sig, SIG_DFL);
    raise(sig);
}


RT_STATIC void terminal_hook(void)
{
    if (!terminal_hooked) {
        terminal_hooked = true;
        atexit(terminal_at_exit);
        signal(SIGINT, terminal_on_signal);
        signal(SIGTERM, terminal_on_signal);
    }
}
