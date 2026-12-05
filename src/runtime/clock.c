#include "features.h"   // IWYU pragma: keep (must come first)

#include <runtime/bstring.h>
#include <runtime/chars.h>
#include <runtime/clock.h>
#include <runtime/init.h>
#include <runtime/stats.h>
#include <runtime/types.h>
#include <runtime/util.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#ifdef _WIN32
    #include <windows.h>
#endif


// Nanoseconds in a second, and jiffies
#define CLOCK_NS UINT64_C(1000000000)
#define CLOCK_HZ UINT64_C(60)


// Jiffies in 'ns' nanoseconds, rounded down
static uint64_t jiffies_in(uint64_t ns)
{
    return ns / CLOCK_NS * CLOCK_HZ + ns % CLOCK_NS * CLOCK_HZ / CLOCK_NS;
}


// The local time of day in jiffies, to the second; 0 if it cannot be told
static uint64_t time_of_day(void)
{
    time_t now = time(NULL);
    const struct tm* local = now == (time_t)-1 ? NULL : localtime(&now);
    if (!local) {
        return 0;
    }
    uint64_t seconds = (uint64_t)local->tm_hour * 3600 + (uint64_t)local->tm_min * 60
                       + (uint64_t)local->tm_sec;
    return seconds * CLOCK_HZ % CLOCK_DAY;   // tm_sec may be 60, a leap second
}


RT_STATIC void clock_init(void)
{
    runtime.clock.start = stats_now().wall;
    runtime.clock.offset = time_of_day();
}


RT_STATIC uint64_t clock_jiffies(void)
{
    uint64_t passed = jiffies_in(stats_now().wall - runtime.clock.start);
    return (runtime.clock.offset + passed % CLOCK_DAY) % CLOCK_DAY;
}


RT_STATIC void clock_set(uint64_t jiffies)
{
    runtime.clock.start = stats_now().wall;
    runtime.clock.offset = jiffies % CLOCK_DAY;
}


RT_STATIC void clock_wait_jiffy(void)
{
#ifdef _WIN32
    Sleep((DWORD)(1000 / CLOCK_HZ));
#else
    struct timespec left;
    left.tv_sec = 0;
    left.tv_nsec = (long)(CLOCK_NS / CLOCK_HZ);
    while (nanosleep(&left, &left) != 0) {
        // Interrupted by a signal: sleep the rest
    }
#endif
}


RT_STATIC bstring clock_hms(void)
{
    uint64_t seconds = clock_jiffies() / CLOCK_HZ;
    unsigned parts[3] = { (unsigned)(seconds / 3600), (unsigned)(seconds / 60 % 60),
                          (unsigned)(seconds % 60) };
    char text[7];
    for (int i = 0; i < 3; ++i) {
        text[2 * i] = (char)('0' + parts[i] / 10);
        text[2 * i + 1] = (char)('0' + parts[i] % 10);
    }
    text[6] = '\0';
    return bstr_from_ascii(range_z(text));
}


RT_STATIC bool clock_parse_hms(bstring str, uint64_t* jiffies)
{
    char_range text = bstr_getr(str);
    if (text.len != 6) {
        return false;
    }
    unsigned parts[3];
    for (int i = 0; i < 3; ++i) {
        char tens = text.str[2 * i];
        char ones = text.str[2 * i + 1];
        if (tens < '0' || tens > '9' || ones < '0' || ones > '9') {
            return false;
        }
        parts[i] = (unsigned)(tens - '0') * 10 + (unsigned)(ones - '0');
    }
    if (parts[0] > 23 || parts[1] > 59 || parts[2] > 59) {
        return false;
    }
    *jiffies = ((uint64_t)parts[0] * 3600 + parts[1] * 60 + parts[2]) * CLOCK_HZ;
    return true;
}
