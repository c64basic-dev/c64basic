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
