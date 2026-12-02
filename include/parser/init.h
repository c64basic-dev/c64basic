#ifndef PARSER_INIT_H
#define PARSER_INIT_H

// Outside the parser module, <parser.h> is included instead of this header
#if !defined(PARSER_MODULE) && !defined(PARSER_H)
    #error "Outside the parser module, include <parser.h>, not <parser/...>"
#endif

#include "parse.h"
#include "token.h"
#include <ast.h>
#include <common.h>
#include <runtime.h>
#include <stdbool.h>


// Globals used by lex.c
typedef struct {
    const char* pos;
    token_tag   tag;
    char_range  text;
    char_buffer no_spaces;  // Text without spaces: names, numbers and line numbers
    // Digits are a line number (LINGET) rather than a number (FIN). Set by
    // lex_start() when the line begins with a digit, by GOTO, GOSUB, GO, RUN
    // and LIST, and by THEN when a digit follows it. Cleared by the line number
    // first on a line and by ':'. A new line starts afresh
    bool        use_linget;
    // In a DATA statement, until ':' or the end of the line
    bool        in_data;
} lex_data;


// Globals used by parse.c
typedef struct {
    ast_line*   line;
    mem_region* saved_region;   // ast.region before parse_line(), restored after
    ast_line*   saved_line;     // ast.line likewise
    const char* file;           // In messages, while parse_prog() runs
    bool        prog_text;      // Lines come from a program text, not typed
                                // in, so messages write them; see msg_prog_line()
    char_buffer text;           // The program parse_prog() parses
    char_buffer scratch;        // For very local and careful use (and reuse)
} parse_data;


// Global data ...
typedef struct {
    lex_data    lex;
    parse_data  parse;
} parser_globals;


// ... and here they are
extern parser_globals parser;


// Initialize module
void init_parser(void);


#endif // PARSER_INIT_H
