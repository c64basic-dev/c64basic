#include <compiler/init.h>
#include <common.h>
#include <stddef.h>


// Global data
compiler_globals compiler;


// Initialize library
void init_compiler(void)
{
    cbuf_init(&compiler.codegen.body, 0);
    compiler.codegen.cap = 0;
    compiler.codegen.labelled = NULL;
}
