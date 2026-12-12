#ifndef ANALYSIS_SYMBOLS_H
#define ANALYSIS_SYMBOLS_H

// Outside the analysis module, <analysis.h> is included instead of this header
#if !defined(ANALYSIS_MODULE) && !defined(ANALYSIS_H)
    #error "Outside the analysis module, include <analysis.h>, not <analysis/...>"
#endif

#include <ast.h>
#include <stdbool.h>


// Find the variables and functions defined by DEF FN in 'prog', set the
// symbol of every e_varref and e_FN, and count how they are used. It can be
// run again whenever the program has changed.
//
// With 'warn', what stops the program on the C64 if it gets there gives a
// warning: an array used with another number of indices than at its first
// use, an array in DIM after it is used or dimensioned (REDIM'D ARRAY), and
// FN without DEF FN. Uses are compared in the order of the text, not of the
// flow, so a warning can be for something that never happens, as when two
// DIM of the same array are on paths that exclude each other. Without
// 'warn', nothing is written.
// NOTE: 'warn' was made for an editor, which would run this after each
// change; the editor is left out by choice (doc/unsupported.txt)
void resolve_variables(ast_prog* prog, bool warn);


#endif // ANALYSIS_SYMBOLS_H
