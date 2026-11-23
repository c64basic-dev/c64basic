#ifndef RUNTIME_INIT_H
#define RUNTIME_INIT_H

#include <stdbool.h>
#include <stddef.h>

#include "chars.h"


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
} runtime_globals;


// ... and here they are
extern runtime_globals runtime;


// Initialize module
void init_runtime(int argc, char* argv[]);


#endif // RUNTIME_INIT_H
