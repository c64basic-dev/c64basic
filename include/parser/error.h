#ifndef PARSER_ERROR_H
#define PARSER_ERROR_H

// Outside the parser module, <parser.h> is included instead of this header
#if !defined(PARSER_MODULE) && !defined(PARSER_H)
    #error "Outside the parser module, include <parser.h>, not <parser/...>"
#endif

#include <runtime.h>
#include <stddef.h>


// Report an error in the line being parsed; they do not return
NORETURN void parse_error(const char* format, ...);
NORETURN void parse_error_at(size_t source_pos, const char* format, ...);
NORETURN void parse_error_syntax(void);
NORETURN void parse_error_lineno(void);


// Report a warning in the line being parsed, and go on
void parse_warning_at(size_t source_pos, const char* format, ...);


#endif // PARSER_ERROR_H
