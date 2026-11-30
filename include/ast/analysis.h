#ifndef AST_ANALYSIS_H
#define AST_ANALYSIS_H

#include "types.h"


// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif


// Analysis of ast.current, shared by the interpreter and the compiler. Each
// function only writes the 'analysis' parts of the tree, which it sets up
// from scratch, so it can be run again whenever the program has changed


// Set the owner, index and number of references of every line, and the
// target of every line number that a statement jumps to: GOTO, GOSUB, ON,
// THEN and RUN, but not LIST. A line that does not exist gets a warning, and
// the target is NULL
void resolve_lines(void);


// Collect all DATA items in the order READ takes them, also those after THEN
void collect_data(void);


#endif // AST_ANALYSIS_H
