#ifndef ANALYSIS_INIT_H
#define ANALYSIS_INIT_H

// Outside the analysis module, <analysis.h> is included instead of this header
#if !defined(ANALYSIS_MODULE) && !defined(ANALYSIS_H)
    #error "Outside the analysis module, include <analysis.h>, not <analysis/...>"
#endif

#include <stddef.h>


// Global data ...
typedef struct {
    struct {
        size_t   cap;       // Allocated size of 'counts'
        size_t*  counts;    // Counted for each symbol by analysis_check_prog()
    } check;
} analysis_globals;


// ... and here they are
extern analysis_globals analysis;


// Initialize module
void init_analysis(void);


#endif // ANALYSIS_INIT_H
