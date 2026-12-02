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


// The line in ast.current with the line number, NULL if none
ast_line* ast_find_line(line_number lineno);


// Function called for each statement by ast_visit_stmts()
typedef void ast_visit_fn(ast_stmt* stmt);


// Call 'visit' for each statement of ast.current in program order, also for
// those in the body of IF, right after the IF
void ast_visit_stmts(ast_visit_fn* visit);


// Name of the file of ast.current for messages, NULL if none
const char* ast_prog_file(void);


#endif // AST_PROG_H
