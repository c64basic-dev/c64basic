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
    compiler.codegen.temps = NULL;
    compiler.codegen.temp_count = 0;
    compiler.codegen.temp_cap = 0;
    compiler.codegen.taken = 0;
    compiler.codegen.constants = NULL;
    compiler.codegen.constant_count = 0;
    compiler.codegen.constant_cap = 0;
    cbuf_init(&compiler.codegen.literal, 0);
    compiler.codegen.defs = NULL;
    compiler.codegen.def_count = 0;
    compiler.codegen.def_cap = 0;
    cbuf_init(&compiler.codegen.functions, 0);
    compiler.complex.progs = NULL;
    compiler.complex.count = 0;
    compiler.complex.cap = 0;
    compiler.complex.loads = NULL;
    compiler.complex.targets = NULL;
    compiler.complex.load_count = 0;
    compiler.complex.load_cap = 0;
}
