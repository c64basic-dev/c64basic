#ifndef AST_DEBUG_H
#define AST_DEBUG_H

#include "types.h"
#include <common.h>

// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif


// Gets internal name
const char* s_name(statement_tag tag);
const char* e_name(expr_tag tag);
const char* r_name(result_type type);
const char* v_name(varref_type type);


// Writes a line in a compact form, mainly for tests
void ast_dump_line(char_buffer* out, const ast_line* line);


#endif // AST_DEBUG_H
