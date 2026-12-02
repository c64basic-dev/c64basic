#include <analysis/init.h>
#include <stddef.h>


// Global data
analysis_globals analysis;


// Initialize library
void init_analysis(void)
{
    analysis.check.cap = 0;
    analysis.check.counts = NULL;
}
