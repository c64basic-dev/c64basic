#include <runtime/init.h>
#include <runtime/pool.h>
#include <runtime/region.h>
#include <runtime/util.h>
#include <testing.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "test_runtime.h"


// Test if 'ptr' is aligned for any type
static bool is_aligned(const void* ptr)
{
    return (uintptr_t)ptr % REGION_ALIGNMENT == 0;
}


// Test if all 'size' bytes at 'ptr' are 'ch'
static bool is_all(const void* ptr, size_t size, int ch)
{
    const unsigned char* pos = (const unsigned char*)ptr;
    while (size--) {
        if (*pos++ != (unsigned char)ch) {
            return false;
        }
    }
    return true;
}


static void test_capacity(void)
{
    TEST(pool_capacity(0) == 0);
    TEST(pool_capacity(1) == 16);
    TEST(pool_capacity(16) == 16);
    TEST(pool_capacity(17) == 32);
    TEST(pool_capacity(100) == 128);
    TEST(pool_capacity(4096) == 4096);
    TEST(pool_capacity(4097) == 8192);
    TEST(pool_capacity(POOL_MAX_SIZE - 1) == POOL_MAX_SIZE);
    TEST(pool_capacity(POOL_MAX_SIZE) == POOL_MAX_SIZE);
    TEST(pool_capacity(POOL_MAX_SIZE + 1) == POOL_MAX_SIZE + 1);

    TEST(pool_class(1) == 0);
    TEST(pool_class(POOL_MIN_SIZE) == 0);
    TEST(pool_class(POOL_MIN_SIZE + 1) == 1);
    TEST(pool_class(POOL_MAX_SIZE) == POOL_CLASSES - 1);
}


static void test_empty(void)
{
    mem_region region;
    mem_pool   pool;
    region_init(&region, 0);
    pool_init(&pool, &region);

    TEST(pool_alloc(&pool, 0) == NULL);
    pool_free(&pool, 0, NULL);
    pool_free(&pool, 10, NULL);
    pool_free(&pool, POOL_MAX_SIZE + 1, NULL);
    TEST(region.first == NULL);

    region_free_all(&region);
}


// Fresh blocks are zeroed, aligned and do not overlap
static void test_fresh(void)
{
    mem_region region;
    mem_pool   pool;
    region_init(&region, 0);
    pool_init(&pool, &region);

    static const size_t sizes[] = { 1, 16, 17, 31, 32, 100, 600, 1000, 3000 };
    char* blocks[elements(sizes)];
    for (size_t i = 0; i < elements(sizes); ++i) {
        size_t cap = pool_capacity(sizes[i]);
        blocks[i] = (char*)pool_alloc(&pool, sizes[i]);
        TEST(blocks[i] != NULL);
        TEST(is_aligned(blocks[i]));
        TEST(is_all(blocks[i], cap, 0));
        memset(blocks[i], (int)(i + 1), cap);
    }
    for (size_t i = 0; i < elements(sizes); ++i) {
        TEST(is_all(blocks[i], pool_capacity(sizes[i]), (int)(i + 1)));
    }

    region_free_all(&region);
}


// Freed blocks are reused within their own class, last freed first
static void test_reuse(void)
{
    mem_region region;
    mem_pool   pool;
    region_init(&region, 0);
    pool_init(&pool, &region);

    void* a = pool_alloc(&pool, 20);
    void* b = pool_alloc(&pool, 30);
    void* c = pool_alloc(&pool, 100);
    TEST(a != b && b != c && a != c);

    pool_free(&pool, 20, a);
    pool_free(&pool, 32, b);    // same capacity as 30
    TEST(pool_alloc(&pool, 17) == b);
    TEST(pool_alloc(&pool, 32) == a);
    void* d = pool_alloc(&pool, 32);
    TEST(d != a && d != b && d != c);

    // Another class is not touched
    pool_free(&pool, 100, c);
    void* e = pool_alloc(&pool, 32);
    TEST(e != c);
    TEST(pool_alloc(&pool, 128) == c);

    // Recycled blocks keep their contents; only fresh ones are zeroed
    memset(c, 'x', 128);
    pool_free(&pool, 128, c);
    TEST(pool_alloc(&pool, 65) == c);
    TEST(is_all((char*)c + sizeof(pool_free_block), 128 - sizeof(pool_free_block), 'x'));

    region_free_all(&region);
}


// Above POOL_MAX_SIZE blocks come from xmalloc() and go back to xfree()
static void test_large(void)
{
    mem_region region;
    mem_pool   pool;
    region_init(&region, 0);
    pool_init(&pool, &region);

    size_t size = POOL_MAX_SIZE + 1;
    char*  ptr  = (char*)pool_alloc(&pool, size);
    TEST(ptr != NULL);
    TEST(region.first == NULL);
    memset(ptr, 'L', size);
    TEST(ptr[size - 1] == 'L');
    pool_free(&pool, size, ptr);

    // The largest pool size still comes from the region
    ptr = (char*)pool_alloc(&pool, POOL_MAX_SIZE);
    TEST(region.first != NULL);
    memset(ptr, 'M', POOL_MAX_SIZE);
    pool_free(&pool, POOL_MAX_SIZE, ptr);
    TEST(pool_alloc(&pool, POOL_MAX_SIZE) == ptr);

    region_free_all(&region);
}


// Many blocks of every class, freed and allocated again, never overlap
static void test_many(void)
{
    mem_region region;
    mem_pool   pool;
    region_init(&region, 0);
    pool_init(&pool, &region);

    enum { COUNT = 300 };
    static unsigned char* blocks[COUNT];
    static size_t         sizes[COUNT];
    for (int round = 0; round < 3; ++round) {
        for (size_t i = 0; i < COUNT; ++i) {
            sizes[i]  = (i * 37 + (size_t)round * 11) % 5000 + 1;
            blocks[i] = (unsigned char*)pool_alloc(&pool, sizes[i]);
            memset(blocks[i], (int)(i & 0xFF), sizes[i]);
        }
        for (size_t i = 0; i < COUNT; ++i) {
            TEST(is_all(blocks[i], sizes[i], (int)(i & 0xFF)));
        }
        for (size_t i = 0; i < COUNT; i += 2) {
            pool_free(&pool, sizes[i], blocks[i]);
        }
        for (size_t i = 1; i < COUNT; i += 2) {
            pool_free(&pool, sizes[i], blocks[i]);
        }
    }

    region_free_all(&region);
}


// POOL_CLASS() agrees with pool_class() and is an integer constant expression
static void test_class_macro(void)
{
    for (size_t size = 1; size <= POOL_MAX_SIZE; ++size) {
        if (POOL_CLASS(size) != pool_class(size)) {
            TEST(POOL_CLASS(size) == pool_class(size));
            break;
        }
    }

    // Would not compile unless constant
    static char array[POOL_CLASS(100) + 1];
    TEST(sizeof(array) == 4);
    switch (pool_class(48)) {
        case POOL_CLASS(48):
            break;
        default:
            TEST(false);
    }
}


// Test type for the object macros
typedef struct {
    double value;
    char   name[40];
} pool_test_object;


static void test_typed(void)
{
    mem_region region;
    mem_pool   pool;
    region_init(&region, 0);
    pool_init(&pool, &region);

    pool_test_object* a = pool_new_object(&pool, pool_test_object);
    pool_test_object* b = pool_new_object(&pool, pool_test_object);
    TEST(a && b && a != b);
    TEST(is_aligned(a));
    a->value = 1.5;
    b->value = 2.5;
    pool_free_object(&pool, pool_test_object, a);
    TEST(pool_new_object(&pool, pool_test_object) == a);

    // Objects and blocks of the same capacity share the free list
    pool_free_object(&pool, pool_test_object, b);
    TEST(pool_alloc(&pool, sizeof(pool_test_object)) == b);
    pool_free(&pool, sizeof(pool_test_object), b);
    TEST(pool_new_object(&pool, pool_test_object) == b);

    // Arrays, small and above POOL_MAX_SIZE
    double* small = pool_new_array(&pool, double, 10);
    TEST(small && is_aligned(small));
    small[9] = 9.0;
    pool_free_array(&pool, double, 10, small);
    TEST(pool_new_array(&pool, double, 9) == small);

    size_t  num   = POOL_MAX_SIZE / sizeof(double) + 1;
    double* large = pool_new_array(&pool, double, num);
    TEST(large != NULL);
    large[num - 1] = 1.0;
    pool_free_array(&pool, double, num, large);

    TEST(pool_new_array(&pool, double, 0) == NULL);
    pool_free_array(&pool, double, 0, NULL);
    pool_free_object(&pool, pool_test_object, NULL);

    region_free_all(&region);
}


// The global pool is ready after init_runtime()
static void test_global(void)
{
    void* ptr = pool_alloc(&runtime.pool, 40);
    TEST(ptr != NULL);
    pool_free(&runtime.pool, 40, ptr);
}


void test_pool(void)
{
    test_capacity();
    test_empty();
    test_fresh();
    test_reuse();
    test_large();
    test_many();
    test_class_macro();
    test_typed();
    test_global();
}
