#ifndef ANALYSIS_GOSUB_H
#define ANALYSIS_GOSUB_H

// Outside the analysis module, <analysis.h> is included instead of this header
#if !defined(ANALYSIS_MODULE) && !defined(ANALYSIS_H)
    #error "Outside the analysis module, include <analysis.h>, not <analysis/...>"
#endif

#include <ast.h>


// Warn about each GOSUB and ON ... GOSUB that its subroutine can get back to
// without RETURN: by calling itself, directly or through other subroutines,
// or by jumping out of the subroutine to where the GOSUB is run again. Each
// time, the stack of GOSUB grows, which the C64 stops after about 24 with
// OUT OF MEMORY; it is a mistake that has not been met yet. build_cfg() must
// have been run. RUN, which empties the stack, is not followed, nor where
// NEXT and RETURN go, which is not known
void warn_gosubs(const ast_prog* prog);


#endif // ANALYSIS_GOSUB_H
