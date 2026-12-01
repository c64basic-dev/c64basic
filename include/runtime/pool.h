#ifndef RUNTIME_POOL_H
#define RUNTIME_POOL_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "alloc.h" // IWYU pragma: keep (alloc_mul() is used by pool_new_array())
#include "region.h"
#include "util.h"
#include <assert.h>
#include <stddef.h>


// Pool allocation: blocks of a few size classes, powers of two from
// POOL_MIN_SIZE to POOL_MAX_SIZE, recycled through a free list per class.
// New blocks come from a region and are never given back to it; larger
// requests go to xmalloc() and xfree(). The caller keeps track of the size of
// each block, so blocks carry no header.
//
// Fresh blocks from the region are zero-initialized, recycled blocks are not:
// never rely on the contents of a new block.


// Size classes
#define POOL_MIN_SIZE 16
#define POOL_MAX_SIZE (64 * 1024)
#define POOL_CLASSES  13    // log2(POOL_MAX_SIZE / POOL_MIN_SIZE) + 1


// A free block holds the link to the next one
typedef struct pool_free_block_struct pool_free_block;
struct pool_free_block_struct {
    pool_free_block* next;
};


// A pool takes new blocks from 'region'
typedef struct {
    mem_region*      region;
    pool_free_block* free[POOL_CLASSES];
} mem_pool;


// Set up
RT_EXTERN void pool_init(mem_pool* pool, mem_region* region);


// PRIVATE - do not call these directly. Slow paths of the inline functions
// below: a new block from the region, and anything above POOL_MAX_SIZE
RT_EXTERN void* pool_alloc_long(mem_pool* pool, size_t size);
RT_EXTERN void  pool_free_long(mem_pool* pool, size_t size, void* ptr);


// Get the size class of 'size', which must be 1 to POOL_MAX_SIZE
// PERF: a count-leading-zeros instruction would make this loop-free
static inline size_t pool_class(size_t size)
{
    size_t index = 0;
    size_t cap   = POOL_MIN_SIZE;
    while (cap < size) {
        cap <<= 1;
        ++index;
    }
    return index;
}


// Size class of 'size', which must be 1 to POOL_MAX_SIZE. An integer constant
// expression when 'size' is one, eg. POOL_CLASS(sizeof(type))
#define POOL_CLASS(size) (                  \
    (size) <= (POOL_MIN_SIZE <<  0) ?  0 :  \
    (size) <= (POOL_MIN_SIZE <<  1) ?  1 :  \
    (size) <= (POOL_MIN_SIZE <<  2) ?  2 :  \
    (size) <= (POOL_MIN_SIZE <<  3) ?  3 :  \
    (size) <= (POOL_MIN_SIZE <<  4) ?  4 :  \
    (size) <= (POOL_MIN_SIZE <<  5) ?  5 :  \
    (size) <= (POOL_MIN_SIZE <<  6) ?  6 :  \
    (size) <= (POOL_MIN_SIZE <<  7) ?  7 :  \
    (size) <= (POOL_MIN_SIZE <<  8) ?  8 :  \
    (size) <= (POOL_MIN_SIZE <<  9) ?  9 :  \
    (size) <= (POOL_MIN_SIZE << 10) ? 10 :  \
    (size) <= (POOL_MIN_SIZE << 11) ? 11 : 12)


// Type-safe allocation. Objects must be at most POOL_MAX_SIZE bytes, and get
// their size class at compile time; arrays may be of any size
#define pool_new_object(pool, type) \
    ((type*)pool_alloc_in_class((pool), sizeof(type), POOL_CLASS(sizeof(type))))
#define pool_free_object(pool, type, ptr) \
    pool_free_in_class((pool), sizeof(type), POOL_CLASS(sizeof(type)), (ptr))
#define pool_new_array(pool, type, num) \
    ((type*)pool_alloc((pool), alloc_mul((num), sizeof(type))))
#define pool_free_array(pool, type, num, ptr) \
    pool_free((pool), (num) * sizeof(type), (ptr))


// Get number of bytes actually reserved for a block of 'size' bytes: the
// size class, or 'size' itself above POOL_MAX_SIZE. 0 for 0
static inline size_t pool_capacity(size_t size)
{
    if (size == 0 || size > POOL_MAX_SIZE) {
        return size;
    }
    return (size_t)POOL_MIN_SIZE << pool_class(size);
}


// PRIVATE - use pool_new_object() instead. Allocate 'size' bytes, 1 to
// POOL_MAX_SIZE, whose size class 'index' is already known
static inline void* pool_alloc_in_class(mem_pool* pool, size_t size,
                                        size_t index)
{
    assert(size - 1 < POOL_MAX_SIZE && index == pool_class(size));
    pool_free_block* block = pool->free[index];
    if (block) {
        pool->free[index] = block->next;
        return block;
    }
    return pool_alloc_long(pool, size);
}


// PRIVATE - use pool_free_object() instead. Give back block of 'size' bytes,
// 1 to POOL_MAX_SIZE, whose size class 'index' is already known
static inline void pool_free_in_class(mem_pool* pool, size_t size,
                                      size_t index, void* ptr)
{
    unused(size);
    assert(size - 1 < POOL_MAX_SIZE && index == pool_class(size));
    if (ptr) {
        pool_free_block* block = (pool_free_block*)ptr;
        block->next = pool->free[index];
        pool->free[index] = block;
    }
}


// Allocate block of pool_capacity(size) bytes, NULL if 'size' is 0. The
// contents are undefined
static inline void* pool_alloc(mem_pool* pool, size_t size)
{
    if (size - 1 < POOL_MAX_SIZE) {
        return pool_alloc_in_class(pool, size, pool_class(size));
    }
    return pool_alloc_long(pool, size);
}


// Give block back to the pool. 'size' is the size it was allocated with, or
// any size with the same capacity. NULL is ignored
static inline void pool_free(mem_pool* pool, size_t size, void* ptr)
{
    if (size - 1 < POOL_MAX_SIZE) {
        pool_free_in_class(pool, size, pool_class(size), ptr);
    } else {
        pool_free_long(pool, size, ptr);
    }
}


#endif // RUNTIME_POOL_H
