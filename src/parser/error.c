#include <ast.h>
#include <common.h>
#include <parser/error.h>
#include <parser/init.h>
#include <parser/token.h>
#include <runtime.h>
#include <stdarg.h>
#include <stddef.h>


// NOTE: va_end() is not reached in the callers, as this does not return.
// See the note on report_va() in common/message.c


// Reports an error at 'source_pos' in the line being parsed
NORETURN static void error_va(size_t source_pos, const char* format, va_list va)
{
    const ast_line* line = parser.parse.line;
    location loc = { parser.parse.file, line->lineno };
    msg_begin(msg_class_error, line->lineno == NO_LINE_NUMBER ? NULL : &loc);
    if (parser.parse.prog_text) {
        msg_prog_line(line->source, source_pos);
    } else {
        msg_source(line->source, source_pos);
    }
    msg_vprint(format, va);
    msg_report();
    die();
}


// Reports a warning at 'source_pos' in the line being parsed, and goes on
static void warning_va(size_t source_pos, const char* format, va_list va)
{
    const ast_line* line = parser.parse.line;
    location loc = { parser.parse.file, line->lineno };
    msg_begin(msg_class_warning, line->lineno == NO_LINE_NUMBER ? NULL : &loc);
    if (parser.parse.prog_text) {
        msg_prog_line(line->source, source_pos);
    } else {
        msg_source(line->source, source_pos);
    }
    msg_vprint(format, va);
    msg_report();
}


// Offset of the current token in the line being parsed
static size_t current_pos(void)
{
    return (size_t)(parser.lex.text.str - parser.parse.line->source);
}


// Reports an error at the current token
void parse_error(const char* format, ...)
{
    va_list va;
    va_start(va, format);
    error_va(current_pos(), format, va);
    va_end(va);
}


// Reports an error at 'source_pos' in the line's source
void parse_error_at(size_t source_pos, const char* format, ...)
{
    va_list va;
    va_start(va, format);
    error_va(source_pos, format, va);
    va_end(va);
}


// Reports a warning at 'source_pos' in the line's source
void parse_warning_at(size_t source_pos, const char* format, ...)
{
    va_list va;
    va_start(va, format);
    warning_va(source_pos, format, va);
    va_end(va);
}


// Reports a syntax error at the current token. A character the lexer does
// not know is named, as "Syntax error" says little about it
void parse_error_syntax(void)
{
    if (parser.lex.tag == t_bad) {
        if (parser.lex.text.len == 0) {
            parse_error("Control character $N is not allowed here",
                (size_t)(unsigned char)parser.lex.text.str[0]);
        }
        codepoint code;
        if (utf8_decode(&code, parser.lex.text.str, parser.lex.text.len)
            != parser.lex.text.len) {
            parse_error("Not valid UTF-8");
        }
        parse_error("Unexpected character '$R'", parser.lex.text);
    }
    parse_error("Syntax error");
}


// Reports a bad line number at the current token
void parse_error_lineno(void)
{
    parse_error("Bad line number");
}
