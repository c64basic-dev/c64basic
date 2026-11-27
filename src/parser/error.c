#include <runtime.h>
#include <common/alloc.h>
#include <parser/init.h>
#include <parser/lex.h>
#include <parser/parse.h>
#include <assert.h>


static void indent(ostream* out)
{
    const char* pos = parser.parse.line->source;
    const char* end = parser.lex.text.str;
    while (pos < end) {
        if (*pos++ == '\t') {
            oputc(out, '\t');
        } else {
            oputc(out, ' ');
        }
    }
}


static void parse_error_begin(ostream* out)
{
    oputz(out, parser.parse.line->source);
    oputc(out, '\n');
    indent(out);
    oputc(out, '^');
    oputc(out, '\n');
}


void parse_error(const char* format, ...)
{
    ostream* out = &std_error;
    parse_error_begin(out);
    va_list va;
    va_start(va, format);
    oprint_va(out, format, va);
    va_end(va);
    oputc(out, '\n');
    die();
}


void error_syntax(void)
{
    parse_error("Syntax error");
}


void error_lineno(void)
{
    parse_error("Bad line number");
}
