#include <runtime/alloc.h>
#include <runtime/pool.h>
#include <runtime/region.h>
#include <runtime/util.h>
#include <assert.h>
#include <stddef.h>


// Initialize pool with empty free lists
RT_STATIC void pool_init(mem_pool* pool, mem_region* region)
{
    assert(POOL_MIN_SIZE % REGION_ALIGNMENT == 0);
    assert(POOL_MIN_SIZE >= sizeof(pool_free_block));
    assert(((size_t)POOL_MIN_SIZE << (POOL_CLASSES - 1)) == POOL_MAX_SIZE);
    pool->region = region;
    for (size_t i = 0; i < POOL_CLASSES; ++i) {
        pool->free[i] = NULL;
    }
}


// See pool_alloc() in pool.h: called when 'size' is 0, the free list is
// empty, or 'size' is above POOL_MAX_SIZE
RT_STATIC void* pool_alloc_long(mem_pool* pool, size_t size)
{
    if (size == 0) {
        return NULL;
    }
    if (size > POOL_MAX_SIZE) {
        return xmalloc(size);
    }
    assert(pool->free[pool_class(size)] == NULL);
    return region_alloc(pool->region, pool_capacity(size));
}


// See pool_free() in pool.h: called for NULL and above POOL_MAX_SIZE
RT_STATIC void pool_free_long(mem_pool* pool, size_t size, void* ptr)
{
    unused(pool);
    unused(size);
    assert(ptr == NULL || size > POOL_MAX_SIZE);
    if (ptr) {
        xfree(ptr);
    }
}
