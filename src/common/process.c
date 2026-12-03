#include <common/cbuffer.h>
#include <common/process.h>
#include <stddef.h>
#include <stdlib.h>
#ifndef _WIN32
    #include <sys/wait.h>
#endif


// Quote an argument for the shell
void process_quote(char_buffer* out, const char* arg)
{
#ifdef _WIN32
    // As the C runtime splits a command line: backslashes are literal, except
    // before a '"', where they must be doubled, as must those at the end
    cbuf_putc(out, '"');
    size_t backslashes = 0;
    for (const char* p = arg; *p; ++p) {
        if (*p == '\\') {
            ++backslashes;
            continue;
        }
        if (*p == '"') {
            backslashes = backslashes * 2 + 1;
        }
        for (; backslashes > 0; --backslashes) {
            cbuf_putc(out, '\\');
        }
        cbuf_putc(out, *p);
    }
    for (backslashes *= 2; backslashes > 0; --backslashes) {
        cbuf_putc(out, '\\');
    }
    cbuf_putc(out, '"');
#else
    // Everything is literal between single quotes, and a single quote is
    // written as '\''
    cbuf_putc(out, '\'');
    for (const char* p = arg; *p; ++p) {
        if (*p == '\'') {
            cbuf_putz(out, "'\\''");
        } else {
            cbuf_putc(out, *p);
        }
    }
    cbuf_putc(out, '\'');
#endif
}


// Run a program and wait for it
int process_run(const char* const argv[])
{
    char_buffer command;
    cbuf_init(&command, 0);
#ifdef _WIN32
    // cmd.exe /c drops the first and last '"' of the line when it begins with
    // one, so the whole line is put in an extra pair
    cbuf_putc(&command, '"');
#endif
    for (size_t i = 0; argv[i]; ++i) {
        if (i > 0) {
            cbuf_putc(&command, ' ');
        }
        process_quote(&command, argv[i]);
    }
#ifdef _WIN32
    cbuf_putc(&command, '"');
#endif
    int status = system(cbuf_getz(&command));
    cbuf_free(&command);
#ifdef _WIN32
    return status;
#else
    if (status == -1 || !WIFEXITED(status)) {
        return -1;
    }
    return WEXITSTATUS(status);
#endif
}
