#include <parser/init.h>
#include <parser/token.h>


// Global data
parser_globals parser;


// Initialize library
void init_parser(void)
{
    init_keywords();
}
