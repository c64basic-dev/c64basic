#ifndef RUNTIME_INIT_H
#define RUNTIME_INIT_H

#include <stdbool.h>
#include <stddef.h>

#include "chars.h"
#include "pool.h"
#include "region.h"
#include "stats.h"


// Control structure for command line handling
typedef struct {
    char_range ego;
    size_t     argc;
    char**     argv;
    size_t     shift;
    bool       options;
} runtime_cmdline;


// Global data ...
typedef struct {
    runtime_cmdline cmdline;
    mem_region      permanent;  // never released
    mem_pool        pool;       // free lists, fed from 'permanent'
    struct {
        timers begin;
    } stats;
} runtime_globals;


// ... and here they are
extern runtime_globals runtime;


// Initialize module
void init_runtime(int argc, char* argv[]);


#endif // RUNTIME_INIT_H
