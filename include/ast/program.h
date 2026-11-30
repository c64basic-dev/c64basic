#ifndef AST_PROGRAM_H
#define AST_PROGRAM_H

#include "types.h"
#include <common.h>
#include <runtime.h>


// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif


// Create and free a program. Freeing it frees its lines too
ast_program* ast_new_program(ustring name, ustring open_path);
void ast_free_program(ast_program* program);


// Change ast.current as when a line with a line number is typed in: the line
// is added, replaces the line with the same number, or, if it has no
// statements, deletes that line. The program takes over 'line'
void ast_program_modify(ast_line* line);


// Add 'line' to the end of ast.current, as when a program is loaded. Its line
// number must be higher than that of the last line, or it is an error. The
// program takes over 'line', and frees it if it is an error
void ast_program_append(ast_line* line);


// The line in ast.current with the line number, NULL if none
ast_line* ast_find_line(line_number lineno);


#endif // AST_PROGRAM_H
