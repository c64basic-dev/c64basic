#include <ast.h>
#include <parser/ast.h>
#include <parser/init.h>
#include <parser/lex.h>
#include <parser/parse.h>
#include <runtime.h>
#include <assert.h>
#include <string.h>


void ast_start(const char* source)
{
    ast_line* line = ast_new_line(NULL, source);
    ast_free_line(parser.parse.line);
    parser.parse.line = line;
}
