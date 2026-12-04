#include <runtime/init.h>
#include <runtime/rnd.h>
#include <runtime/stats.h>
#include <runtime/types.h>
#include <runtime/util.h>
#include <stdint.h>
#include <string.h>
#include <time.h>


// Where every run starts, as the C64 does after power on
#define RND_START_SEED UINT64_C(0x0C64BA51C0FFEE00)


// One step of SplitMix64: the next value after 'x', well mixed. Used to fill
// the state of xoshiro256** from one number, as its authors recommend
static uint64_t splitmix64(uint64_t* x)
{
    uint64_t z = (*x += UINT64_C(0x9E3779B97F4A7C15));
    z = (z ^ (z >> 30)) * UINT64_C(0xBF58476D1CE4E5B9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94D049BB133111EB);
    return z ^ (z >> 31);
}


static uint64_t rotl(uint64_t x, int k)
{
    return (x << k) | (x >> (64 - k));
}


// Start the generator again at 'seed'
RT_STATIC void rnd_seed(uint64_t seed)
{
    for (int i = 0; i < 4; ++i) {
        runtime.rnd.state[i] = splitmix64(&seed);
    }
}


// Mix 'part' into 'hash'
static uint64_t mix_in(uint64_t hash, uint64_t part)
{
    hash ^= part;
    return splitmix64(&hash);
}


// Start the generator again at a seed from the clock. The calendar time
// differs between runs, the nanosecond clocks within a run, the address of a
// local variable between runs on most systems, and the count makes every
// seed of a run new, even if no clock has moved
RT_STATIC void rnd_seed_clock(void)
{
    int local = 0;
    timers now = stats_now();
    uint64_t hash = mix_in(0, ++runtime.rnd.clock_seeds);
    hash = mix_in(hash, (uint64_t)time(NULL));
    hash = mix_in(hash, now.wall);
    hash = mix_in(hash, now.cpu);
    hash = mix_in(hash, (uint64_t)(uintptr_t)&local);
    rnd_seed(hash);
}


// The next number of xoshiro256**, made into one of the 2^53 doubles from 0
// up to 1, evenly spaced
RT_STATIC floating rnd_next(void)
{
    uint64_t* s = runtime.rnd.state;
    uint64_t result = rotl(s[1] * 5, 7) * 9;
    uint64_t t = s[1] << 17;
    s[2] ^= s[0];
    s[3] ^= s[1];
    s[1] ^= s[2];
    s[0] ^= s[3];
    s[2] ^= t;
    s[3] = rotl(s[3], 45);
    return (floating)(result >> 11) * (1.0 / 9007199254740992.0);
}


// RND
RT_STATIC floating rnd_basic(floating num)
{
    if (num < 0) {
        uint64_t bits;
        memcpy(&bits, &num, sizeof(bits));
        rnd_seed(bits);
    } else if (num == 0) {
        rnd_seed_clock();
    }
    return rnd_next();
}


// Where the generator starts, called by init_runtime()
RT_STATIC void rnd_init(void)
{
    rnd_seed(RND_START_SEED);
    runtime.rnd.clock_seeds = 0;
}
