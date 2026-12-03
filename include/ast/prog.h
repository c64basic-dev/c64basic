#ifndef AST_PROG_H
#define AST_PROG_H

// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif

#include "types.h"
#include <common.h>
#include <runtime.h>


// Create and free a program. Freeing it frees its lines too
ast_prog* ast_new_prog(ustring name, ustring open_path);
void ast_free_prog(ast_prog* prog);


// Change ast.current as when a line with a line number is typed in: the line
// is added, replaces the line with the same number, or, if it has no
// statements, deletes that line. The program takes over 'line'
void ast_prog_modify(ast_line* line);


// Add 'line' to the end of ast.current, as when a program is loaded. Its line
// number must be higher than that of the last line, or it is an error. The
// program takes over 'line', and frees it if it is an error
void ast_prog_append(ast_line* line);


// The line in 'prog' with the line number, NULL if none
ast_line* ast_find_line(const ast_prog* prog, line_number lineno);


// Function called by ast_visit_stmts() for each statement, with the 'user'
// given to it
typedef void ast_visit_stmt_fn(void* user, ast_stmt* stmt);


// Call 'visit' for each statement of 'prog' in program order, also for those
// in the body of IF, right after the IF. What depends on the kind of
// statement, such as the meaning of its parameters, is up to 'visit'
void ast_visit_stmts(const ast_prog* prog, ast_visit_stmt_fn* visit, void* user);


// Function called by ast_visit_expr() for each node of an expression, with
// the 'user' given to it
typedef void ast_visit_expr_fn(void* user, ast_expr* expr);


// Visit 'expr' and all its sub-expressions, depth first: 'pre' is called for
// a node before its sub-expressions, as when nodes are wanted in the order
// they are read, and 'post' after them, as when the values of the
// sub-expressions are needed first. Either may be NULL
void ast_visit_expr(ast_expr* expr, ast_visit_expr_fn* pre, ast_visit_expr_fn* post,
                    void* user);


// Name of the file of 'prog' for messages, NULL if none
const char* ast_prog_file(const ast_prog* prog);


#endif // AST_PROG_H
