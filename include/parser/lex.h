#ifndef PARSER_LEX_H
#define PARSER_LEX_H

// Outside the parser module, <parser.h> is included instead of this header
#if !defined(PARSER_MODULE) && !defined(PARSER_H)
    #error "Outside the parser module, include <parser.h>, not <parser/...>"
#endif


// Lexing of one line at a time; the current token is in 'parser.lex'
void lex_start(const char* line);
void lex_next(void);


#endif // PARSER_LEX_H
