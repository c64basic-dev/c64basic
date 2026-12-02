#ifndef AST_STMT_H
#define AST_STMT_H

// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif

#include "types.h"


// Allocates a statement with the given tag
ast_stmt* ast_new_stmt(stmt_tag tag);
void ast_add_stmt(ast_stmt_list* list, ast_stmt* stmt);


// Appends an item, all zero, to 'list' and returns it
ast_data_item* ast_add_data_item(ast_data_list* list);


#endif // AST_STMT_H
