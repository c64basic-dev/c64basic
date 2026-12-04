#ifndef RUNTIME_RND_H
#define RUNTIME_RND_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "types.h"
#include "util.h"
#include <stdint.h>


// Random numbers for RND. The generator is xoshiro256**, not the one of the
// C64, so the numbers differ from the C64's, but it behaves as on the C64:
// every run starts at the same place, as the C64 does after power on


// The state of the generator, in runtime_globals
typedef struct {
    uint64_t    state[4];
    uint64_t    clock_seeds;    // Seeds taken from the clock so far
} rnd_state;


// Start the generator where every run starts; called by init_runtime()
RT_EXTERN void rnd_init(void);


// Start the generator again at 'seed'
RT_EXTERN void rnd_seed(uint64_t seed);


// Start the generator again at a seed taken from the clock, which is new
// every time, also within the same tick of the clock
RT_EXTERN void rnd_seed_clock(void);


// The next number, at least 0 and less than 1
RT_EXTERN floating rnd_next(void);


// RND(num): with num > 0 the next number; with num < 0 the generator starts
// again at a seed made from num, so the same num gives the same numbers;
// with num = 0 it starts again at a seed from the clock. Either way, the
// result is the next number
RT_EXTERN floating rnd_basic(floating num);


#endif // RUNTIME_RND_H
