#ifndef AST_CHECK_H
#define AST_CHECK_H

// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif

#include "types.h"
#include <stdbool.h>


// Checks that a tree is as the parser builds it: the parameters and
// arguments are as <ast/info.h> describes them, every node has the right type,
// belongs to its line and has a position inside it, the lists are consistent,
// and what is known about values agrees with itself. A tree that is not is a
// bug, which is reported as an error at the position of the bad node


// Check one line
void ast_check_line(const ast_line* line);


// Check all lines of 'prog', and that their line numbers increase. With
// 'analysis', also check the results of resolve_lines() and collect_data(),
// which must both have been run on it. The analysis module checks what it
// adds with analysis_check_prog()
void ast_check_prog(const ast_prog* prog, bool analysis);


#endif // AST_CHECK_H
