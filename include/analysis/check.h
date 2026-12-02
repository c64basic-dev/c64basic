#ifndef ANALYSIS_CHECK_H
#define ANALYSIS_CHECK_H

// Outside the analysis module, <analysis.h> is included instead of this header
#if !defined(ANALYSIS_MODULE) && !defined(ANALYSIS_H)
    #error "Outside the analysis module, include <analysis.h>, not <analysis/...>"
#endif

#include <ast.h>


// Check 'prog' and the results of all analysis of it, which must have been
// run: first as ast_check_prog() with analysis, then what resolve_variables()
// found. A tree that is not right is a bug, reported as an error at the
// position of the bad node
void analysis_check_prog(const ast_prog* prog);


#endif // ANALYSIS_CHECK_H
