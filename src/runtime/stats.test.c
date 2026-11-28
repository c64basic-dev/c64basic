#include <runtime/stats.h>
#include <testing.h>
#include <stdint.h>
#include "test_runtime.h"


// Keeps the compiler from optimizing the busy loop away
static volatile uint64_t sink;


// Burn processor time until the processor clock has moved, or give up
static timers busy_wait(void)
{
    timers begin = stats_now();
    timers spent = stats_since(begin);
    for (uint64_t i = 0; spent.cpu == 0 && i < 1000; ++i) {
        for (uint64_t j = 0; j < 100000; ++j) {
            sink = sink + j;
        }
        spent = stats_since(begin);
    }
    return spent;
}


// Time never goes backwards
static void test_monotonic(void)
{
    timers a = stats_now();
    timers b = stats_now();
    TEST(b.wall >= a.wall);
    TEST(b.cpu >= a.cpu);
}


// Working uses processor time
static void test_busy(void)
{
    timers spent = busy_wait();
    TEST(spent.cpu > 0);
    TEST(spent.wall > 0);
}


// Sleeping takes real time but next to no processor time
static void test_sleep(void)
{
    timers begin = stats_now();
    test_sleep_ms(50);
    timers spent = stats_since(begin);
    TEST(stats_ms(spent.wall) >= 50.0);
    TEST(stats_ms(spent.cpu) < 25.0);
}


static void test_convert(void)
{
    TEST(stats_ms(0) == 0.0);
    TEST(stats_ms(1500000u) == 1.5);
    TEST(stats_ms(UINT64_C(2000000000)) == 2000.0);
}


void test_stats(void)
{
    test_monotonic();
    test_busy();
    test_sleep();
    test_convert();
}
