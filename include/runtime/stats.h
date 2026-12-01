#ifndef RUNTIME_STATS_H
#define RUNTIME_STATS_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "util.h"
#include <stdint.h>


// A point in time, or the time between two points, in nanoseconds
typedef struct {
    uint64_t wall;  // real time, from a clock that never goes backwards
    uint64_t cpu;   // processor time used by the program
} timers;


// Measure
RT_EXTERN timers stats_now(void);
RT_EXTERN timers stats_since(timers begin);


// Convert nanoseconds to milliseconds, keeping the fraction
static inline double stats_ms(uint64_t ns)
{
    return (double)ns / 1e6;
}


#endif // RUNTIME_STATS_H
