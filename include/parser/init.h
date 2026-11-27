#ifndef PARSER_INIT_H
#define PARSER_INIT_H

#include "common/alloc.h"
#include "token.h"
#include "parse.h"
#include <common/cbuffer.h>
#include <runtime/chars.h>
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
