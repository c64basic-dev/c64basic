#include <common/cbuffer.h>
#include <common/cmdline.h>
#include <common/message.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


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


// The name of the program, as in the usage
static char_range program_name(void)
{
    return cmdline_ego();
}


// Whether 'arg' is the option 'name', or 'name' followed by '=' and an
// argument, which is then set in '*value'; only for options beginning with
// "--"
static bool is_option(const char* arg, const char* name, const char** value)
{
    if (!name) {
        return false;
    }
    if (equals_zz(arg, name)) {
        *value = NULL;
        return true;
    }
    size_t len = strlen(name);
    if (name[1] == '-' && strncmp(arg, name, len) == 0 && arg[len] == '=') {
        *value = arg + len + 1;
        return true;
    }
    return false;
}


// Take an option
size_t cmdline_take(const cmdline_spec* spec, const char** arg)
{
    const char* option = cmdline_shift();
    const char* value = NULL;
    if (is_option(option, "--help", &value) && !value) {
        char_buffer help;
        cbuf_init(&help, 0);
        cmdline_help(&help, spec);
        fputs(cbuf_getz(&help), stdout);
        cbuf_free(&help);
        exit(EXIT_SUCCESS);
    }
    for (size_t i = 0; i < spec->count; ++i) {
        const cmdline_opt* opt = &spec->opts[i];
        if (is_option(option, opt->name, &value) || is_option(option, opt->other, &value)) {
            if (!opt->arg) {
                if (value) {
                    msg_error("Option $Z takes no argument", opt->name);
                }
            } else if (!value && opt->arg[0] != '[') {
                // Not through cmdline_shift(), which would skip "--"
                if (runtime.cmdline.shift == runtime.cmdline.argc) {
                    msg_error("Option $Z must be followed by $Z", opt->name, opt->arg);
                }
                value = runtime.cmdline.argv[runtime.cmdline.shift++];
            }
            *arg = value;
            return i;
        }
    }
    msg_error("Bad option: $Z (see $R --help)", option, program_name());
    return spec->count;
}


// Write one option to the help
static void help_option(char_buffer* out, const char* name, const char* other,
                        const char* arg, const char* help)
{
    size_t begin = cbuf_len(out);
    cbuf_putz(out, "  ");
    cbuf_putz(out, name);
    if (other) {
        cbuf_putz(out, ", ");
        cbuf_putz(out, other);
    }
    if (arg && arg[0] == '[') {
        // It may be left out, and is then only given after '='
        cbuf_putz(out, "[=");
        cbuf_putz(out, arg + 1);
    } else if (arg) {
        // As an option with "--" takes it: after '=', or as the next argument
        cbuf_putc(out, name[1] == '-' ? '=' : ' ');
        cbuf_putz(out, arg);
    }
    size_t width = cbuf_len(out) - begin;
    do {
        cbuf_putc(out, ' ');
    } while (++width < 30);
    cbuf_putz(out, help);
    cbuf_putc(out, '\n');
}


// Write the help
void cmdline_help(char_buffer* out, const cmdline_spec* spec)
{
    cbuf_putz(out, "Usage: ");
    cbuf_putr(out, program_name());
    cbuf_putc(out, ' ');
    cbuf_putz(out, spec->usage);
    cbuf_putz(out, "\n");
    cbuf_putz(out, spec->about);
    cbuf_putz(out, "\nOptions:\n");
    for (size_t i = 0; i < spec->count; ++i) {
        const cmdline_opt* opt = &spec->opts[i];
        help_option(out, opt->name, opt->other, opt->arg, opt->help);
    }
    help_option(out, "--help", NULL, NULL, "Write this help and stop");
}


// The command line is wrong
void cmdline_bad(const cmdline_spec* spec)
{
    msg_error("Usage: $R $Z (see $R --help)", program_name(), spec->usage, program_name());
}
