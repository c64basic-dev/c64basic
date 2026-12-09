#include <runtime/bstring.h>
#include <runtime/chars.h>
#include <runtime/clock.h>
#include <testing.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include "test_runtime.h"


// Whether 'str' is 'expect'; 'str' is released
static bool is(bstring str, const char* expect)
{
    bool same = equals_rz(bstr_getr(str), expect);
    bstr_release(str);
    return same;
}


// Whether the clock reads 'jiffies', or a little more, as time passes
static bool near(uint64_t jiffies)
{
    uint64_t now = clock_jiffies();
    return now >= jiffies && now < jiffies + 60;
}


// The clock starts at the local time of day, within a second or two, unless
// midnight comes in between
static void test_start(void)
{
    time_t now = time(NULL);
    const struct tm* local = localtime(&now);
    clock_init();
    uint64_t expect = ((uint64_t)local->tm_hour * 3600 + (uint64_t)local->tm_min * 60
                       + (uint64_t)local->tm_sec) * 60 % CLOCK_DAY;
    uint64_t jiffies = clock_jiffies();
    TEST(jiffies < CLOCK_DAY);
    TEST((jiffies >= expect && jiffies < expect + 120) || expect >= CLOCK_DAY - 120);
}


// The clock can be set, and is shown as HHMMSS
static void test_set(void)
{
    clock_set(60 * 3661);
    TEST(near(60 * 3661));
    TEST(is(clock_hms(), "010101"));
    clock_set(CLOCK_DAY - 60);
    TEST(is(clock_hms(), "235959"));
    test_sleep_ms(20);
    TEST(clock_jiffies() >= CLOCK_DAY - 60 && clock_jiffies() < CLOCK_DAY);
    clock_set(CLOCK_DAY + 5);
    TEST(near(5));
}


// TI$ is set as on the C64, which takes almost any six characters
static void test_parse(void)
{
    static const struct {
        const char* text;
        bool        ok;
        uint64_t    jiffies;
    } cases[] = {
        { "000000", true, 0 }, { "123456", true, 60 * (12 * 3600 + 34 * 60 + 56) },
        { "235959", true, 60 * 86399 }, { "240000", true, 0 }, { "006000", true, 216000 },
        { "000060", true, 3600 }, { "12345X", true, 2719800 }, { "0000A0", true, 10200 },
        { "0000:0", true, 6000 }, { "999999", true, 4969124 }, { "AB0000", true, 0 },
        { "12345", false, 0 }, { "1234567", false, 0 }, { "", false, 0 },
        { " 12345", false, 0 }, { "00 001", false, 0 }, { "0000/9", false, 0 },
        // CHR$(165) is 117 seconds, and CHR$(176) -128, which is below 0 and
        // so a day or more; a character the C64 does not have is not taken
        { "00000\xC2\xA5", true, 7020 }, { "00000\xC2\xB0", true, 0 },
        { "00000\xE2\x82\xAC", false, 0 },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        bstring str = bstr_from_utf8_lenient(range_z(cases[i].text));
        uint64_t jiffies = 99;
        bool ok = clock_parse_hms(str, &jiffies);
        TEST(ok == cases[i].ok);
        TEST(!ok || jiffies == cases[i].jiffies);
        bstr_release(str);
    }
}


// Tests of clock.c
void test_clock(void)
{
    test_start();
    test_set();
    test_parse();
    clock_init();
}
