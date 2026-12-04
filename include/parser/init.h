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
    ast_line*   line;           // Being parsed by parse_line(), NULL otherwise
    ast_prog*   prog;           // Being loaded by parse_prog(), NULL otherwise
    const char* file;           // In messages, while parse_prog() runs
    bool        prog_text;      // Lines come from a program text, not typed
                                // in, so messages write them; see msg_prog_line()
    char_buffer text;           // The program parse_prog() parses
    char_buffer scratch;        // For very local and careful use (and reuse)
    // Only for tests: '!', which is never valid in BASIC, is an operand of
    // the expression e_test, which only the parser and ast modules know, so
    // tests can rely on it never being supported, as by the compiler
    bool        test_syntax;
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


// Bring the module, and the ast module, back to rest after an error went on
// with longjmp() to common.on_error: the line being parsed is freed, and so
// is a program being loaded, which then is no longer ast.current
void parser_recover(void);


#endif // PARSER_INIT_H
