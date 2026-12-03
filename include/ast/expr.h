#ifndef AST_EXPR_H
#define AST_EXPR_H

// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif

#include "types.h"
#include <common.h>
#include <runtime.h>


// Create a node in the line being built, see ast_begin_line(), with no
// sub-expressions and nothing known about its value: an expression of any
// kind, or a line number
ast_expr* ast_new_expr(expr_tag tag, result_type result);
ast_expr* ast_new_lineno(line_number lineno);


// Append 'expr' to 'array', which grows in the region of the line being
// built
void ast_add_expr(ast_expr_array* array, ast_expr* expr);


// The key of a variable or function: its normalized name and type, see
// ast_varref. The parser sets it in every e_varref and e_FN
ustring ast_varref_key(const ast_varref* varref);


#endif // AST_EXPR_H
