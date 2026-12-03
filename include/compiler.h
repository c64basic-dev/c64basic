#ifndef COMPILER_H
#define COMPILER_H

// Gathers the public headers for users of the compiler library. The compiler
// library itself includes the headers it needs one by one
#ifdef COMPILER_LIBRARY
    #error "<compiler.h> is not for use inside the compiler library"
#endif


// IWYU pragma: begin_exports
#include "compiler/codegen.h"
#include "compiler/compile.h"
#include "compiler/init.h"
// IWYU pragma: end_exports


#endif // COMPILER_H
