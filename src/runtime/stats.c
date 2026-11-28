// clock_gettime() is POSIX, not C99, so ask for it before any header
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
    #define _POSIX_C_SOURCE 200112L
#endif

#include <runtime/stats.h>
#include <stdint.h>
#include <time.h>

#ifdef _WIN32
    #include <windows.h>
#endif


// Nanoseconds per second
#define NS_PER_SEC UINT64_C(1000000000)


// Which clocks to use: Windows, POSIX or only standard C
#if defined(_WIN32)
    #define STATS_WINDOWS
#elif defined(CLOCK_MONOTONIC) && defined(CLOCK_PROCESS_CPUTIME_ID)
    #define STATS_POSIX
#endif


#ifndef STATS_POSIX

// Convert 'count' ticks of a clock running at 'freq' ticks per second to
// nanoseconds, without overflowing for counts that fit in 64 bits
static uint64_t ticks_to_ns(uint64_t count, uint64_t freq)
{
    return count / freq * NS_PER_SEC + count % freq * NS_PER_SEC / freq;
}

#endif


#if defined(STATS_WINDOWS)

// Real time from the performance counter
static uint64_t wall_ns(void)
{
    LARGE_INTEGER count;
    LARGE_INTEGER freq;
    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&freq);
    return ticks_to_ns((uint64_t)count.QuadPart, (uint64_t)freq.QuadPart);
}


// Processor time, user and kernel, in units of 100 ns. clock() is no use
// here: on Windows it measures real time
static uint64_t cpu_ns(void)
{
    FILETIME created, exited, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
        return 0;
    }
    uint64_t k = (uint64_t)kernel.dwHighDateTime << 32 | kernel.dwLowDateTime;
    uint64_t u = (uint64_t)user.dwHighDateTime << 32 | user.dwLowDateTime;
    return (k + u) * 100;
}

#elif defined(STATS_POSIX)

// Read a POSIX clock, 0 if it is not available
static uint64_t posix_clock_ns(clockid_t id)
{
    struct timespec ts;
    if (clock_gettime(id, &ts) != 0) {
        return 0;
    }
    return (uint64_t)ts.tv_sec * NS_PER_SEC + (uint64_t)ts.tv_nsec;
}


// Real time from the monotonic clock
static uint64_t wall_ns(void)
{
    return posix_clock_ns(CLOCK_MONOTONIC);
}


// Processor time of the whole process
static uint64_t cpu_ns(void)
{
    return posix_clock_ns(CLOCK_PROCESS_CPUTIME_ID);
}

#else

// Real time with only standard C: whole seconds, and it may go backwards
static uint64_t wall_ns(void)
{
    return (uint64_t)time(NULL) * NS_PER_SEC;
}


// Processor time with only standard C
static uint64_t cpu_ns(void)
{
    clock_t ticks = clock();
    if (ticks == (clock_t)-1) {
        return 0;
    }
    return ticks_to_ns((uint64_t)ticks, (uint64_t)CLOCKS_PER_SEC);
}

#endif


// Get current time
timers stats_now(void)
{
    timers t;
    t.wall = wall_ns();
    t.cpu  = cpu_ns();
    return t;
}


// Get time passed since 'begin', got by stats_now()
timers stats_since(timers begin)
{
    timers end = stats_now();
    timers diff;
    diff.wall = end.wall - begin.wall;
    diff.cpu  = end.cpu - begin.cpu;
    return diff;
}
