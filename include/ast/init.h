#ifndef AST_INIT_H
#define AST_INIT_H

// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif

#include "types.h"
#include <common.h>
#include <runtime.h>


// Where new nodes go: the line being built and its region, see
// ast_begin_line(). Both are NULL when no line is being built
typedef struct {
    mem_region*  region;
    ast_line*    line;
} ast_builder;


// Global data ...
typedef struct {
    ast_builder  build;
    ast_prog*    current;   // The program that the editor works on
    char_buffer  key;       // Built by ast_varref_key()
    struct {
        size_t   cap;           // Allocated size of 'counts'
        size_t*  counts;        // Jumps counted for each line by ast_check_prog()
    } check;
} ast_globals;


// ... and here they are
extern ast_globals ast;


// Initialize module
void init_ast(void);


// Bring the module back to rest after an error went on with longjmp() to
// common.on_error: no line is being built any more
void ast_recover(void);


#endif // AST_INIT_H
