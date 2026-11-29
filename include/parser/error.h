#ifndef PARSER_ERROR_H
#define PARSER_ERROR_H

// Outside the parser module, <parser.h> is included instead of this header
#if !defined(PARSER_MODULE) && !defined(PARSER_H)
    #error "Outside the parser module, include <parser.h>, not <parser/...>"
#endif


void parse_error(const char* format, ...);
void parse_error_syntax(void);
void parse_error_lineno(void);


#endif // PARSER_ERROR_H
