#include <ast/init.h>
#include <common.h>
#include <runtime.h>
#include <stddef.h>


// Global data
ast_globals ast;


// Initialize library
void init_ast(void)
{
    ast.build.region = NULL;
    ast.build.line = NULL;
    ast.current = NULL;
    cbuf_init(&ast.key, 0);
    ast.check.cap = 0;
    ast.check.counts = NULL;
}


// Back to rest after an error
void ast_recover(void)
{
    ast.build.region = NULL;
    ast.build.line = NULL;
}
