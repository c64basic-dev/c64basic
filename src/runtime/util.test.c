#include <runtime/util.h>
#include <testing.h>
#include "test_runtime.h"


void test_util(void)
{
    TEST(!is_power_of_two(0));
    TEST(is_power_of_two(1));
    TEST(is_power_of_two(2));
    TEST(!is_power_of_two(3));
    TEST(is_power_of_two(4));
    TEST(!is_power_of_two(5));
    TEST(!is_power_of_two(100));
    TEST(!is_power_of_two(((size_t)1 << 20) - 17));
    TEST(is_power_of_two((size_t)1 << 20));
    TEST(!is_power_of_two(((size_t)1 << 20) + 42));
}

