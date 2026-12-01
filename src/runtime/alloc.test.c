#include <runtime/alloc.h>
#include <testing.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "test_runtime.h"


static bool is_all(const void* data, size_t size, uint8_t val)
{
    const uint8_t* pos = (const uint8_t*)data;
    const uint8_t* end = pos + size;
    while (pos < end) {
        if (*pos++ != val) {
            return false;
        }
    }
    return true;
}


static void set_all(void* data, size_t size, uint8_t val)
{
    memset(data, val, size);
}


void test_alloc(void)
{
    uint8_t*  ptr;
    uint16_t* u16ptr;

    xfree(NULL);

    ptr = (uint8_t*)xmalloc(42);
    set_all(ptr, 42, 111);
    TEST(is_all(ptr, 42, 111));

    ptr = (uint8_t*)xrealloc(ptr, 92);
    set_all(ptr+42, 92-42, 17);
    TEST(is_all(ptr, 42, 111));
    TEST(is_all(ptr+42, 92-42, 17));
    xfree(ptr);
    xfree(xrealloc(NULL, 38));

    ptr = (uint8_t*)xcalloc(123, 3);
    TEST(is_all(ptr, 123*3, 0));
    xfree(ptr);
    xfree(xcalloc(0, 3));

    u16ptr = xcalloc_object(uint16_t);
    TEST(is_all(u16ptr, sizeof(uint16_t), 0));
    xfree(u16ptr);

    u16ptr = xcalloc_array(uint16_t, 15);
    TEST(is_all(u16ptr , sizeof(uint16_t)*15, 0));
    xfree(u16ptr);

    u16ptr = xmalloc_object(uint16_t);
    xfree(u16ptr);

    u16ptr = xmalloc_array(uint16_t, 17);
    xfree(u16ptr);

    // Products that fit; one that does not ends the program
    TEST(alloc_mul(3, 5) == 15);
    TEST(alloc_mul(0, SIZE_MAX) == 0);
    TEST(alloc_mul(SIZE_MAX, 0) == 0);
    TEST(alloc_mul(SIZE_MAX, 1) == SIZE_MAX);
    TEST(alloc_mul(SIZE_MAX / 3, 3) == SIZE_MAX / 3 * 3);
}
