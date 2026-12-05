#ifndef COMPILER_INIT_H
#define COMPILER_INIT_H

// Outside the compiler module, <compiler.h> is included instead of this header
#if !defined(COMPILER_MODULE) && !defined(COMPILER_H)
    #error "Outside the compiler module, include <compiler.h>, not <compiler/...>"
#endif

#include <ast.h>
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
        // The string expressions held in temporaries for the C statement
        // being written, b_t1 first; 'taken' is one whose reference was
        // handed on, so it is not released, 0 if none
        const ast_expr** temps;
        size_t      temp_count;
        size_t      temp_cap;
        size_t      taken;
        // The string literals of the program, as constants b_c_1 and on
        const ast_expr** constants;
        size_t      constant_count;
        size_t      constant_cap;
        char_buffer literal;    // A literal with its control codes translated
        // The DEF FN statements of the program, in program order, and the
        // C functions made of them, written before the blocks
        const ast_stmt** defs;
        size_t      def_count;
        size_t      def_cap;
        char_buffer functions;
    } codegen;                  // Kept here, so an error that goes on at
                                // common.on_error leaks nothing
    // The program complex that compile_load() found: the programs, the
    // first being ast.current, and each LOAD with the index of the program
    // it loads
    struct {
        ast_prog**      progs;
        size_t          count;
        size_t          cap;
        const ast_stmt** loads;
        size_t*         targets;
        size_t          load_count;
        size_t          load_cap;
    } complex;
} compiler_globals;


// ... and here they are
extern compiler_globals compiler;


// Initialize module
void init_compiler(void);


#endif // COMPILER_INIT_H
