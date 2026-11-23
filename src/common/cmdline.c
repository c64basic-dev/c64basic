#include <common/cbuffer.h>
#include <common/cmdline.h>
#include <runtime/chars.h>
#include <runtime/init.h>
#include <stdbool.h>
#include <stddef.h>


// Silently process "--" end-of-options marker
static void dash_dash(void)
{
    if (runtime.cmdline.options && runtime.cmdline.shift < runtime.cmdline.argc) {
        const char* arg = runtime.cmdline.argv[runtime.cmdline.shift];
        if (equals_zz(arg, "--")) {
            runtime.cmdline.options = false;
            ++runtime.cmdline.shift;
        }
    }
}


// Test if one or more argument remain
bool cmdline_more(void)
{
    dash_dash();
    return runtime.cmdline.shift < runtime.cmdline.argc;
}


// Test if next argument is an option, "-" only is not an option
bool cmdline_option(void)
{
    if (cmdline_more() && runtime.cmdline.options) {
        const char* arg = runtime.cmdline.argv[runtime.cmdline.shift];
        if (arg[0] == '-' && arg[1]) {
            return true;
        }
    }
    return false;
}


// Get next argument and shift it away, NULL if no more arguments
const char* cmdline_shift(void)
{
    return cmdline_more()
        ? runtime.cmdline.argv[runtime.cmdline.shift++]
        : NULL;
}


// Get rest of arguments as a string
// Returns number of arguments found
size_t cmdline_rest(char_buffer* buf)
{
    cbuf_clear(buf);

    size_t n = 0;
    while (cmdline_more()) {
        const char* arg = cmdline_shift();
        if (*arg) {
            if (n++) {
                cbuf_putc(buf, ' ');
            }
            cbuf_putz(buf, arg);
        }
    }
    return n;
}
