#include <ast/init.h>
#include <common.h>
#include <runtime.h>


// Global data
 ast_globals ast;


 // Initialize library
void init_ast(void)
{
    ast.region = &runtime.permanent;
    cbuf_init(&ast.key, 0);
}
