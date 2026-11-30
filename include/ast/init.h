#ifndef AST_INIT_H
#define AST_INIT_H

#include <common.h>
#include "ast/types.h"


// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif


// Global data ...
typedef struct {
    mem_region*  region;    // New nodes are allocated here ...
    ast_line*    line;      // ... and belong to this line
    ast_program* current;
    ast_program* primary;
} ast_globals;


// ... and here they are
extern ast_globals ast;


// Initialize module
void init_ast(void);


#endif // AST_INIT_H
