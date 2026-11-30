#include <ast.h>
#include <parser/ast.h>
#include <parser/init.h>
#include <parser/lex.h>
#include <parser/parse.h>
#include <runtime.h>
#include <assert.h>
#include <string.h>


// Start a new line, allocated from 'region', or self-contained if NULL
void ast_start(const char* source, mem_region* region)
{
    ast_line* line = ast_new_line(region, source);
    ast_free_line(parser.parse.line);
    parser.parse.line = line;
}
