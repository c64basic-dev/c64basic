#ifndef AST_INIT_H
#define AST_INIT_H

#include <common.h>


// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif

// Global data ...
typedef struct {
    mem_region* region;
} ast_globals;


// ... and here they are
extern ast_globals ast;



// Initialize module
void init_ast(void);


#endif // AST_INIT_H
