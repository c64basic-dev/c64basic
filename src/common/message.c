#include <common/cbuffer.h>
#include <common/chars.h>
#include <common/init.h>
#include <common/message.h>
#include <runtime.h>
#include <assert.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>


// Name of a message class as shown to the user
static const char* class_name(msg_class cls)
{
    switch (cls) {
        case msg_class_info   : return "info";
        case msg_class_warning: return "warning";
        case msg_class_error  : return "error";
        default         : return "(bad)";
    }
}


// Writes white space up to 'end' in 'source', one per code point, keeping
// tabs as tabs. Each byte of bad UTF-8 counts as one, as terminals usually
// show it as one U+FFFD
static void indent(ostream* out, const char* source, const char* end)
{
    const char* pos = source;
    while (pos < end) {
        codepoint code;
        size_t size = utf8_decode(&code, pos, (size_t)(end - pos));
        pos += size ? size : 1;
        oputc(out, code == '\t' ? '\t' : ' ');
    }
}


// Start a new message, without location if 'loc' is NULL
void msg_begin(msg_class cls, const location* loc)
{
    msg_data* msg = &common.msg;
    assert(!msg->building);
    msg->hidden = false;
    if (cls == msg_class_warning) {
        switch (msg->warning_mode) {
            case msg_warnings_show     : break;
            case msg_warnings_hide     : msg->hidden = true; break;
            case msg_warnings_as_errors: cls = msg_class_error; break;
            default                    : assert(false); break;
        }
    }
    msg->building = true;
    msg->cls      = cls;
    msg->has_loc  = loc != NULL;
    if (loc) {
        msg->loc = *loc;
    }
    msg->has_source = false;
    msg->show_source = false;
    msg->column = 0;
    cbuf_clear(&msg->text);
    cbuf_ostream(&msg->stream, &msg->text);
}


// Add formatted text, as by oprint_va()
void msg_vprint(const char* format, va_list va)
{
    assert(common.msg.building);
    oprint_va(&common.msg.stream, format, va);
}


// Add formatted text, as by oprint()
void msg_print(const char* format, ...)
{
    va_list va;
    va_start(va, format);
    msg_vprint(format, va);
    va_end(va);
}


// Add the source line and where in it the problem is. The line, up to its
// end, is copied, so it may be freed before msg_report()
void msg_source(const char* source, size_t column)
{
    msg_data* msg = &common.msg;
    assert(msg->building);
    cbuf_clear(&msg->source);
    cbuf_putn(&msg->source, source, (size_t)(skip_to_eol(source) - source));
    msg->has_source = true;
    msg->show_source = false;
    msg->column = column;
}


// Add a line of the program and where in it the problem is, as
// msg_source(), but the line is written even when interactive
void msg_prog_line(const char* source, size_t column)
{
    msg_source(source, column);
    common.msg.show_source = true;
}


// Stream writing to the text of the message being built
ostream* msg_stream(void)
{
    assert(common.msg.building);
    return &common.msg.stream;
}


// Write the message being reported to 'out': the source line unless
// interactive, '^' under the column, then the location, the class and the text
static void write_message(ostream* out)
{
    msg_data* msg = &common.msg;
    if (msg->has_source) {
        const char* source = cbuf_getz(&msg->source);
        if (!common.interactive || msg->show_source) {
            oputz(out, source);
            oputc(out, '\n');
        }
        indent(out, source, source + msg->column);
        oputz(out, "^\n");
    }
    if (msg->has_loc) {
        oputa(out, msg->loc);
        oputz(out, ": ");
    }
    oputz(out, class_name(msg->cls));
    oputz(out, ": ");
    oputr(out, cbuf_getr(&msg->text));
    oputc(out, '\n');
}


// Write the message, as write_message() describes. After an error, go on at
// common.on_error if interactive, and otherwise end the program. An error that
// ends the program while messages are captured is written to the output used
// before msg_capture() too, so it is not lost with the program
void msg_report(void)
{
    msg_data* msg = &common.msg;
    assert(msg->building);
    msg->building = false;
    if (msg->hidden) {
        return;
    }
    ++msg->counts[msg->cls];
    write_message(msg->out);

    if (msg->cls == msg_class_error) {
        if (common.interactive) {
            assert(common.on_error != NULL);
            if (common.on_error) {
                longjmp(*common.on_error, 1);
            }
        }
        if (msg->saved_out) {
            write_message(msg->saved_out);
        }
        die();
    }
}


// Write messages to 'buf' instead of the current output
void msg_capture(char_buffer* buf)
{
    msg_data* msg = &common.msg;
    assert(msg->saved_out == NULL);
    cbuf_ostream(&msg->capture, buf);
    msg->saved_out = msg->out;
    msg->out = &msg->capture;
}


// Write messages to the output used before msg_capture() again
void msg_release(void)
{
    msg_data* msg = &common.msg;
    assert(msg->saved_out != NULL);
    msg->out = msg->saved_out;
    msg->saved_out = NULL;
}


// NOTE: The standard requires every va_start() to be matched by a va_end()
// in the same function. That is not reached when an error ends the program
// or goes on with longjmp(), and formatting can end the program too, through
// out_of_memory(). As va_end() does nothing on all common platforms, this is
// accepted rather than worked around


// Report a whole message, without location if 'loc' is NULL
static void report_va(msg_class cls, const location* loc, const char* format,
                      va_list va)
{
    msg_begin(cls, loc);
    msg_vprint(format, va);
    msg_report();
}


// Report information without location or source line
void msg_info(const char* format, ...)
{
    va_list va;
    va_start(va, format);
    report_va(msg_class_info, NULL, format, va);
    va_end(va);
}


// Report a warning without location or source line
void msg_warning(const char* format, ...)
{
    va_list va;
    va_start(va, format);
    report_va(msg_class_warning, NULL, format, va);
    va_end(va);
}


// Report an error without location or source line; does not return
void msg_error(const char* format, ...)
{
    va_list va;
    va_start(va, format);
    report_va(msg_class_error, NULL, format, va);
    va_end(va);
    die();
}


// Report information at 'loc', without source line
void msg_info_at(location loc, const char* format, ...)
{
    va_list va;
    va_start(va, format);
    report_va(msg_class_info, &loc, format, va);
    va_end(va);
}


// Report a warning at 'loc', without source line
void msg_warning_at(location loc, const char* format, ...)
{
    va_list va;
    va_start(va, format);
    report_va(msg_class_warning, &loc, format, va);
    va_end(va);
}


// Report an error at 'loc', without source line; does not return
void msg_error_at(location loc, const char* format, ...)
{
    va_list va;
    va_start(va, format);
    report_va(msg_class_error, &loc, format, va);
    va_end(va);
    die();
}
