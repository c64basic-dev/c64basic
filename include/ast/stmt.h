#ifndef AST_STMT_H
#define AST_STMT_H

// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif

#include "types.h"


// Create a statement in the line being built, see ast_begin_line(), with no
// parameters
ast_stmt* ast_new_stmt(stmt_tag tag);


// Append 'stmt', if not NULL, to 'list'
void ast_add_stmt(ast_stmt_list* list, ast_stmt* stmt);


// Append an item, all zero, to 'list', which grows in the region of the line
// being built, and return it
ast_data_item* ast_add_data_item(ast_data_list* list);


#endif // AST_STMT_H
