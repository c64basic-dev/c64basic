#ifndef AST_LINE_H
#define AST_LINE_H

// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif

#include "types.h"
#include <runtime.h>


ast_line* ast_new_line(mem_region* region, const char* source);
void ast_free_line(ast_line* line);


#endif // AST_LINE_H
