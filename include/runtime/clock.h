#ifndef RUNTIME_CLOCK_H
#define RUNTIME_CLOCK_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "bstring.h"
#include "types.h"
#include "util.h"
#include <stdbool.h>
#include <stdint.h>


// The clock of TI and TI$. As on the C64, it counts jiffies, 60 a second,
// and starts again at 0 after 24 hours. Unlike the C64, which starts it at 0
// at power on, it starts at the local time of day, so TI$ shows the time
// and RND(-TI) differs from run to run, as it does on a C64 that has been on
// for a while. Setting TI$ moves this clock only, never the system's


// Jiffies in 24 hours, where the clock starts again at 0
#define CLOCK_DAY UINT64_C(5184000)


// The state of the clock, in runtime_globals
typedef struct {
    uint64_t    start;      // Wall time in nanoseconds when it was at 'offset'
    uint64_t    offset;     // Jiffies at 'start'
} clock_state;


// Start the clock at the local time of day; called by init_runtime()
RT_EXTERN void clock_init(void);


// TI: the jiffies now
RT_EXTERN uint64_t clock_jiffies(void);


// Set the clock to 'jiffies', which must be less than CLOCK_DAY
RT_EXTERN void clock_set(uint64_t jiffies);


// Wait about a jiffy, a 60th of a second, without using the processor, as
// WAIT does between its looks at the memory
RT_EXTERN void clock_wait_jiffy(void);


// TI$: the clock as six digits, HHMMSS
RT_EXTERN bstring clock_hms(void);


// Read the six digits HHMMSS of 'str', as set to TI$, into jiffies, as the
// C64 does: each character is its code less that of "0", taken as a byte
// with a sign, so "12345X" is taken too, and the hours, minutes and seconds
// are not checked. The jiffies are kept to three bytes, and a day or more
// is 0, as the C64 puts TI back to 0 at its next jiffy. False if 'str' does
// not have six characters, or one of them comes before "0"
RT_EXTERN bool clock_parse_hms(bstring str, uint64_t* jiffies);


#endif // RUNTIME_CLOCK_H
