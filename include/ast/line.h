#ifndef AST_LINE_H
#define AST_LINE_H

// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif

#include "types.h"
#include <runtime.h>


// Create a line with a copy of the first line of 'source', and no line number
// or statements. With 'region' NULL the line has a region of its own, which
// holds the line and all its nodes, and is freed with it by ast_free_line().
// Otherwise the line and its nodes are in 'region', and ast_free_line() does
// nothing
ast_line* ast_new_line(mem_region* region, const char* source);
void ast_free_line(ast_line* line);


// Start building 'line': until ast_end_line(), new nodes go to its region and
// belong to it. Only one line is built at a time, and nodes can only be
// created while a line is built. If building stops with longjmp(), the one
// who catches it calls ast_recover()
void ast_begin_line(ast_line* line);
void ast_end_line(void);


#endif // AST_LINE_H
