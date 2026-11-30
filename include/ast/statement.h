#ifndef AST_STATEMENT_H
#define AST_STATEMENT_H

#include "types.h"

// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif


// Allocates a statement with the given tag
ast_statement* ast_new_statement(statement_tag tag);
void ast_add_statement(ast_statement_list* list, ast_statement* stmt);


// Appends an item, all zero, to 'list' and returns it
ast_data_item* ast_add_data_item(ast_data_list* list);


#endif // AST_STATEMENT_H
