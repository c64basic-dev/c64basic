#ifndef ANALYSIS_H
#define ANALYSIS_H

// Gathers the public headers for users of the analysis library. The analysis
// library itself includes the headers it needs one by one
#ifdef ANALYSIS_LIBRARY
    #error "<analysis.h> is not for use inside the analysis library"
#endif


// IWYU pragma: begin_exports
#include "analysis/cfg.h"
#include "analysis/check.h"
#include "analysis/gosub.h"
#include "analysis/integers.h"
#include "analysis/init.h"
#include "analysis/stack.h"
#include "analysis/symbols.h"
// IWYU pragma: end_exports


#endif // ANALYSIS_H
