#include <runtime/init.h>
#include <runtime/rnd.h>
#include <runtime/types.h>
#include <testing.h>
#include <stdbool.h>
#include <stddef.h>
#include "test_runtime.h"


// How many numbers the tests of the range and the mean draw
#define DRAWS 100000


// The same seed gives the same numbers; another seed others
static void test_seed(void)
{
    rnd_seed(42);
    floating a = rnd_next();
    floating b = rnd_next();
    rnd_seed(42);
    TEST(rnd_next() == a);
    TEST(rnd_next() == b);
    TEST(a != b);
    rnd_seed(43);
    TEST(rnd_next() != a);
}


// Every run starts at the same place
static void test_start(void)
{
    rnd_init();
    floating a = rnd_next();
    rnd_next();
    rnd_init();
    TEST(rnd_next() == a);
}


// The numbers are at least 0 and less than 1, and their mean is near 1/2:
// for DRAWS numbers, its standard deviation is about 0.0009
static void test_range(void)
{
    rnd_seed(1);
    bool in_range = true;
    floating sum = 0;
    for (size_t i = 0; i < DRAWS; ++i) {
        floating x = rnd_next();
        in_range = in_range && x >= 0 && x < 1;
        sum += x;
    }
    TEST(in_range);
    floating mean = sum / DRAWS;
    TEST(mean > 0.49 && mean < 0.51);
}


// RND: a negative number starts again at a seed of its own, so the same
// number gives the same numbers, and a positive one goes on
static void test_basic(void)
{
    floating a = rnd_basic(-1);
    floating b = rnd_basic(1);
    TEST(rnd_basic(-1) == a);
    TEST(rnd_basic(7) == b);
    TEST(rnd_basic(-2) != a);
    TEST(rnd_basic(-1.5) != a);
}


// Seeds from the clock are new every time, even many in a row, which are
// likely to come within the same tick of a clock
static void test_clock_seeds(void)
{
    rnd_seed_clock();
    floating a = rnd_next();
    bool all_new = true;
    for (int i = 0; i < 100; ++i) {
        all_new = all_new && rnd_basic(0) != a;
    }
    TEST(all_new);
    TEST(runtime.rnd.clock_seeds == 101);
}


// Tests of rnd.c
void test_rnd(void)
{
    test_seed();
    test_start();
    test_range();
    test_basic();
    runtime.rnd.clock_seeds = 0;
    test_clock_seeds();
    rnd_init();
}
