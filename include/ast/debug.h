#ifndef AST_DEBUG_H
#define AST_DEBUG_H

#include "types.h"
#include <common.h>
#include <stdbool.h>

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


// Writes a program or a program complex, one line per line of the program.
// With 'analysis', the results of resolve_lines() and collect_data() are
// written too, which must have been run
void ast_dump_program(char_buffer* out, const ast_program* program, bool analysis);
void ast_dump_complex(char_buffer* out, const ast_complex* complex, bool analysis);


// Write the same as a tree: one node per line, indented by its depth, with
// all the information each node holds. With 'analysis' as above
void ast_dump_line_tree(char_buffer* out, const ast_line* line, bool analysis);
void ast_dump_program_tree(char_buffer* out, const ast_program* program, bool analysis);
void ast_dump_complex_tree(char_buffer* out, const ast_complex* complex, bool analysis);


#endif // AST_DEBUG_H
