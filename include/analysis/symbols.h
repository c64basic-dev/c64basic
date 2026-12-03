#ifndef ANALYSIS_SYMBOLS_H
#define ANALYSIS_SYMBOLS_H

// Outside the analysis module, <analysis.h> is included instead of this header
#if !defined(ANALYSIS_MODULE) && !defined(ANALYSIS_H)
    #error "Outside the analysis module, include <analysis.h>, not <analysis/...>"
#endif

#include <ast.h>


// Find the variables and functions defined by DEF FN in 'prog', set the
// symbol of every e_varref and e_FN, and count how they are used. An array
// used with another number of indices than at its first use, and FN without
// DEF FN, get a warning, as they stop the program on the C64 when it gets
// there. It can be run again whenever the program has changed. The
// interpreter does not need it: it creates variables as the program runs
void resolve_variables(ast_prog* prog);


#endif // ANALYSIS_SYMBOLS_H
