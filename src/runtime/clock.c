#include "features.h"   // IWYU pragma: keep (must come first)

#include <runtime/bstring.h>
#include <runtime/chars.h>
#include <runtime/clock.h>
#include <runtime/init.h>
#include <runtime/stats.h>
#include <runtime/types.h>
#include <runtime/utf8.h>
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
    int64_t digits[6];
    size_t count = 0;
    for (size_t pos = 0; pos < text.len; ) {
        codepoint code;
        pos += utf8_decode_lenient(&code, text.str + pos, text.len - pos);
        if (count == 6 || code < '0' || code > 0xFFu) {
            return false;
        }
        // As the C64 takes the code minus that of "0" as a byte with a sign
        int64_t digit = (int64_t)((code - '0') & 0xFFu);
        digits[count++] = digit >= 128 ? digit - 256 : digit;
    }
    if (count != 6) {
        return false;
    }
    int64_t hours = digits[0] * 10 + digits[1];
    int64_t minutes = digits[2] * 10 + digits[3];
    int64_t seconds = digits[4] * 10 + digits[5];
    int64_t total = ((hours * 60 + minutes) * 60 + seconds) * (int64_t)CLOCK_HZ;
    // Three bytes, as TI on the C64, which a day or more puts back to 0
    uint64_t value = (uint64_t)total & UINT64_C(0xFFFFFF);
    *jiffies = value >= CLOCK_DAY ? 0 : value;
    return true;
}
