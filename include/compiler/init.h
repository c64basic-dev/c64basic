#ifndef COMPILER_INIT_H
#define COMPILER_INIT_H

// Outside the compiler module, <compiler.h> is included instead of this header
#if !defined(COMPILER_MODULE) && !defined(COMPILER_H)
    #error "Outside the compiler module, include <compiler.h>, not <compiler/...>"
#endif

#include <common.h>
#include <stdbool.h>
#include <stddef.h>


// Global data ...
typedef struct {
    struct {
        char_buffer body;       // The code of the blocks, before it is known
                                // which labels are used
        size_t      cap;        // Allocated size of 'labelled'
        bool*       labelled;   // For each block: it gets a label
    } codegen;                  // Kept here, so an error that goes on at
                                // common.on_error leaks nothing
} compiler_globals;


// ... and here they are
extern compiler_globals compiler;


// Initialize module
void init_compiler(void);


#endif // COMPILER_INIT_H
