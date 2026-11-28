#include <runtime/chars.h>
#include <runtime/region.h>
#include <testing.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "test_runtime.h"


// Test if 'ptr' is aligned for any type the region is meant for
static bool is_aligned(const void* ptr)
{
    return (uintptr_t)ptr % REGION_ALIGNMENT == 0;
}


// Test if all 'size' bytes at 'ptr' are 'ch'
static bool is_all(const void* ptr, size_t size, int ch)
{
    const unsigned char* bytes = (const unsigned char*)ptr;
    for (size_t i = 0; i < size; ++i) {
        if (bytes[i] != (unsigned char)ch) {
            return false;
        }
    }
    return true;
}


// Count blocks in region
static size_t count_blocks(const mem_region* reg)
{
    size_t n = 0;
    for (const mem_block* block = reg->first; block; block = block->next) {
        ++n;
    }
    return n;
}


// Empty region and zero-size allocation
static void test_empty(void)
{
    mem_region reg;
    region_init(&reg, 0);

    TEST(region_alloc(&reg, 0) == NULL);
    TEST(reg.first == NULL);
    region_free_all(&reg);
    TEST(reg.first == NULL);

    // Freeing twice is harmless
    region_free_all(&reg);
    TEST(reg.first == NULL);
}


// Small allocations come from the current block, in order and aligned
static void test_small(void)
{
    mem_region reg;
    region_init(&reg, 1024);

    char* ptr1 = (char*)region_alloc(&reg, 17);
    TEST(ptr1 != NULL);
    TEST(is_aligned(ptr1));
    TEST(count_blocks(&reg) == 1);
    TEST(reg.size == reg.block_size);
    TEST(reg.free < reg.block_size);
    memset(ptr1, 1, 17);

    // Next allocation follows the first, after rounding up for alignment
    size_t free_before = reg.free;
    char* ptr2 = (char*)region_alloc(&reg, 1);
    TEST(is_aligned(ptr2));
    TEST(ptr2 > ptr1);
    TEST((size_t)(ptr2 - ptr1) >= 17);
    TEST((size_t)(ptr2 - ptr1) < 17 + REGION_ALIGNMENT);
    TEST(reg.free == free_before - REGION_ALIGNMENT);
    TEST(count_blocks(&reg) == 1);
    memset(ptr2, 2, 1);

    // Half a block still fits in what is left of the current block
    mem_block* old_first = reg.first;
    size_t half = reg.block_size / 2;
    char* ptr3 = (char*)region_alloc(&reg, half);
    TEST(reg.first == old_first);
    TEST(count_blocks(&reg) == 1);
    TEST(is_aligned(ptr3));
    memset(ptr3, 3, half);

    TEST(is_all(ptr1, 17, 1));
    TEST(is_all(ptr2, 1, 2));
    TEST(is_all(ptr3, half, 3));

    region_free_all(&reg);
    TEST(reg.first == NULL);
    TEST(reg.size == 0);
    TEST(reg.free == 0);
    TEST(reg.block_size == 1024);
}


// When the current block is full, a new one becomes current
static void test_new_block(void)
{
    mem_region reg;
    region_init(&reg, 256);

    size_t quarter = reg.block_size / 4;
    unsigned char* ptrs[8];
    for (size_t i = 0; i < 8; ++i) {
        ptrs[i] = (unsigned char*)region_alloc(&reg, quarter);
        TEST(is_aligned(ptrs[i]));
        memset(ptrs[i], (int)i, quarter);
    }
    TEST(count_blocks(&reg) == 2);
    TEST(reg.free == 0);

    // The next allocation needs a third block
    mem_block* old_first = reg.first;
    unsigned char* ptr = (unsigned char*)region_alloc(&reg, 1);
    TEST(count_blocks(&reg) == 3);
    TEST(reg.first != old_first);
    TEST(reg.first->next == old_first);
    *ptr = 0xFF;

    // Earlier allocations are untouched: pointers stay valid
    for (size_t i = 0; i < 8; ++i) {
        TEST(is_all(ptrs[i], quarter, (int)i));
    }
    TEST(*ptr == 0xFF);

    region_free_all(&reg);
}


// Allocations of more than half a block get a block of their own, linked in
// after the current block, which stays current
static void test_large(void)
{
    mem_region reg;
    region_init(&reg, 1024);

    char* small = (char*)region_alloc(&reg, 17);
    memset(small, 1, 17);
    mem_block* old_first = reg.first;
    size_t free_before = reg.free;

    // Does not fit in what is left of the current block
    size_t size = reg.block_size;
    char* large = (char*)region_alloc(&reg, size);
    TEST(large != NULL);
    TEST(is_aligned(large));
    TEST(reg.first == old_first);
    TEST(reg.first->next != NULL);
    TEST(count_blocks(&reg) == 2);
    TEST(reg.free == free_before);
    memset(large, 2, size);

    // The current block is still used for small allocations
    char* small2 = (char*)region_alloc(&reg, 1);
    TEST(reg.first == old_first);
    TEST(small2 > small && small2 < small + reg.block_size);
    *small2 = 3;

    TEST(is_all(small, 17, 1));
    TEST(is_all(large, size, 2));
    TEST(*small2 == 3);

    region_free_all(&reg);
}


// A large allocation in an empty region, followed by small ones
static void test_large_first(void)
{
    mem_region reg;
    region_init(&reg, 1024);

    size_t size = 4 * reg.block_size;
    char* large = (char*)region_alloc(&reg, size);
    TEST(large != NULL);
    TEST(is_aligned(large));
    TEST(count_blocks(&reg) == 1);
    TEST(reg.free == 0);
    memset(large, 1, size);

    // The large block counts as full, so a small allocation gets a new block
    char* small = (char*)region_alloc(&reg, 17);
    TEST(count_blocks(&reg) == 2);
    TEST(reg.size == reg.block_size);
    TEST(reg.free < reg.block_size);
    memset(small, 2, 17);

    TEST(is_all(large, size, 1));
    TEST(is_all(small, 17, 2));

    region_free_all(&reg);
}


// A block size of 0 selects the default, and the region can be reused after
// region_free_all()
static void test_default_and_reuse(void)
{
    mem_region reg;
    region_init(&reg, 0);

    TEST(region_alloc(&reg, 1) != NULL);
    TEST(reg.block_size > 0);
    size_t block_size = reg.block_size;
    region_free_all(&reg);
    TEST(reg.block_size == block_size);

    for (int round = 0; round < 3; ++round) {
        for (size_t i = 0; i < 100; ++i) {
            char* ptr = (char*)region_alloc(&reg, i + 1);
            TEST(ptr != NULL);
            TEST(is_aligned(ptr));
            memset(ptr, round, i + 1);
        }
        TEST(count_blocks(&reg) > 1);
        region_free_all(&reg);
        TEST(reg.first == NULL);
    }
}


// All memory from a region is zero-initialized
static void test_zeroed(void)
{
    mem_region reg;
    region_init(&reg, 256);

    for (size_t i = 0; i < 50; ++i) {
        size_t size = (i % 7) * 13 + 1;
        unsigned char* ptr = (unsigned char*)region_alloc(&reg, size);
        TEST(is_all(ptr, size, 0));
        memset(ptr, 0xAA, size);
    }
    unsigned char* large = (unsigned char*)region_alloc(&reg, 1000);
    TEST(is_all(large, 1000, 0));

    region_free_all(&reg);
}


// A block size that is not a multiple of REGION_ALIGNMENT keeps 'free' one,
// so the fast path in region_alloc() stays correct
static void test_odd_block_size(void)
{
    mem_region reg;
    region_init(&reg, 1001);

    char*      prev       = NULL;
    mem_block* prev_block = NULL;
    for (size_t i = 0; i < 200; ++i) {
        size_t size = i % 5 + 1;
        char* ptr = (char*)region_alloc(&reg, size);
        TEST(is_aligned(ptr));
        TEST(reg.free % REGION_ALIGNMENT == 0);
        TEST(reg.free <= reg.size);
        if (reg.first == prev_block) {
            TEST(ptr > prev);
        }
        memset(ptr, 1, size);
        prev       = ptr;
        prev_block = reg.first;
    }
    TEST(count_blocks(&reg) > 1);

    region_free_all(&reg);
}


// Type-safe allocation macros
static void test_macros(void)
{
    typedef struct {
        int    i;
        double d;
        void*  p;
    } node;

    mem_region reg;
    region_init(&reg, 0);

    node* n = region_object(&reg, node);
    TEST(n != NULL);
    TEST(is_aligned(n));
    TEST(n->i == 0);
    TEST(n->d == 0.0);
    TEST(n->p == NULL);

    node* array = region_array(&reg, node, 10);
    TEST(is_aligned(array));
    TEST(array != n);
    for (size_t i = 0; i < 10; ++i) {
        TEST(array[i].i == 0);
        TEST(array[i].p == NULL);
        array[i].i = (int)i;
    }
    TEST(region_array(&reg, node, 0) == NULL);

    n->i = 42;
    for (size_t i = 0; i < 10; ++i) {
        TEST(array[i].i == (int)i);
    }
    TEST(n->i == 42);

    region_free_all(&reg);
}


// Copying strings to the region
static void test_copy(void)
{
    mem_region reg;
    region_init(&reg, 0);

    char* z = region_copy_z(&reg, "PRINT");
    TEST(equals_zz(z, "PRINT"));

    char* n = region_copy_n(&reg, "GOTO 100", 4);
    TEST(equals_zz(n, "GOTO"));

    char* r = region_copy_r(&reg, range_n("A$=B$", 2));
    TEST(equals_zz(r, "A$"));

    char* empty1 = region_copy_z(&reg, "");
    char* empty2 = region_copy_n(&reg, NULL, 0);
    TEST(empty1 != NULL && empty1[0] == '\0');
    TEST(empty2 != NULL && empty2[0] == '\0');
    TEST(empty1 != empty2);

    // Copies are independent of the source
    char source[] = "LEN";
    char* copy = region_copy_z(&reg, source);
    source[0] = 'X';
    TEST(equals_zz(copy, "LEN"));

    // A string larger than a block
    char long_str[3000];
    memset(long_str, 'x', sizeof(long_str) - 1);
    long_str[sizeof(long_str) - 1] = '\0';
    char* long_copy = region_copy_z(&reg, long_str);
    TEST(equals_zz(long_copy, long_str));
    TEST(equals_zz(z, "PRINT"));

    region_free_all(&reg);
}


void test_region(void)
{
    test_empty();
    test_small();
    test_new_block();
    test_large();
    test_large_first();
    test_default_and_reuse();
    test_zeroed();
    test_odd_block_size();
    test_macros();
    test_copy();
}
