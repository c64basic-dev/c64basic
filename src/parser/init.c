#include <ast.h>
#include <common.h>
#include <parser/init.h>
#include <parser/token.h>
#include <runtime.h>


// Global data
parser_globals parser;


// Initialize library
void init_parser(void)
{
    init_keywords();
    cbuf_init(&parser.parse.text, 16*K);
}


// Back to rest after an error
void parser_recover(void)
{
    ast_recover();
    ast_free_line(parser.parse.line);
    parser.parse.line = NULL;
    if (parser.parse.prog) {
        if (ast.current == parser.parse.prog) {
            ast.current = NULL;
        }
        ast_free_prog(parser.parse.prog);
        parser.parse.prog = NULL;
    }
    parser.parse.prog_text = false;
}
