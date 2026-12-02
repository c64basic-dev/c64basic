#ifndef AST_INIT_H
#define AST_INIT_H

// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif

#include "types.h"
#include <common.h>
#include <runtime.h>


// Global data ...
typedef struct {
    mem_region*  region;    // New nodes are allocated here ...
    ast_line*    line;      // ... and belong to this line
    ast_prog* current;
    ast_prog* primary;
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


#endif // AST_INIT_H
