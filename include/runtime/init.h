#ifndef RUNTIME_INIT_H
#define RUNTIME_INIT_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include <stdbool.h>
#include <stddef.h>

#include "chars.h"
#include "clock.h"
#include "cpu.h"
#include "disk.h"
#include "input.h"
#include "keyboard.h"
#include "memory.h"
#include "pool.h"
#include "region.h"
#include "rnd.h"
#include "screen.h"
#include "stats.h"
#include "util.h"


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
    size_t          live_strings;   // bstrings allocated and not released
    rnd_state       rnd;            // The random numbers of RND
    clock_state     clock;          // The clock of TI and TI$
    input_state     input;          // The line INPUT takes apart
    keyboard_state  keyboard;       // The keyboard, standard input
    screen_state    screen;         // The screen, standard output
    memory_state    memory;         // The memory of POKE and PEEK
    cpu_state       cpu;            // The 6510 of SYS and USR
    disk_state      disks;          // The disk drives, devices 8 to 15
    struct {
        timers begin;
    } stats;
} runtime_globals;


// ... and here they are
RT_EXTERN runtime_globals runtime;


// Initialize module
RT_EXTERN void init_runtime(int argc, char* argv[]);


#endif // RUNTIME_INIT_H
