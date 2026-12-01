#ifndef RUNTIME_REGION_H
#define RUNTIME_REGION_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "alloc.h" // IWYU pragma: keep (alloc_mul() is used by region_array())
#include "chars.h"
#include "util.h"
#include <stddef.h>
#include <stdint.h>


// Region allocation: many small objects are allocated from a region and are
// all released together by region_free_all(). There is no way to release a
// single object. Memory from a region is always zero-initialized and aligned
// for any type.


// Union of the types with the strictest alignment
typedef union {
    uint64_t    integer;
    long double floating;
    void*       ptr;
    void        (*func)(void);
} aligned_union;


// Only used to find the alignment of aligned_union
typedef struct {
    char          pad;
    aligned_union aligned;
} aligned_probe;


// Alignment of everything allocated from a region
#define REGION_ALIGNMENT offsetof(aligned_probe, aligned)


// Block of memory owned by a region, the data follows the header
typedef struct mem_block_struct mem_block;
struct mem_block_struct {
    mem_block*    next;
    aligned_union aligned;
};


// A region: 'first' is the current block, followed by older blocks. 'size'
// and 'free' are the size and free space at the end of the current block;
// 'free' is always a multiple of REGION_ALIGNMENT. 'block_size' is the size
// of new blocks, 0 means default
typedef struct {
    mem_block* first;
    size_t     size;
    size_t     free;
    size_t     block_size;
} mem_region;


// Type-safe allocation
#define region_object(reg, type)     ((type*)region_alloc((reg), sizeof(type)))
#define region_array(reg, type, num) ((type*)region_alloc((reg), alloc_mul((num), sizeof(type))))


// Set up and tear down
RT_EXTERN void region_init(mem_region* reg, size_t block_size);
RT_EXTERN void region_free_all(mem_region* reg);


// Slow path of region_alloc()
RT_EXTERN void* region_alloc_long(mem_region* reg, size_t size);


// Copy string to region, always nul-terminated
RT_EXTERN char* region_copy_n(mem_region* reg, const char* str, size_t len);
RT_EXTERN char* region_copy_z(mem_region* reg, const char* str);
RT_EXTERN char* region_copy_r(mem_region* reg, char_range range);


// Round 'size' up to a multiple of REGION_ALIGNMENT
static inline size_t region_align(size_t size)
{
    return (size + REGION_ALIGNMENT - 1) & ~(REGION_ALIGNMENT - 1);
}


// Start of the data area of a block
static inline char* region_block_data(mem_block* block)
{
    return (char*)&block->aligned;
}


// Allocate 'size' bytes, NULL if 'size' is 0. Because 'free' is a multiple of
// REGION_ALIGNMENT, 'size <= free' implies 'region_align(size) <= free' and
// rules out overflow, so the fast path needs no further checks
static inline void* region_alloc(mem_region* reg, size_t size)
{
    if (size - 1 < reg->free) {
        char* ptr = region_block_data(reg->first) + (reg->size - reg->free);
        reg->free -= region_align(size);
        return ptr;
    }
    return region_alloc_long(reg, size);
}


#endif // RUNTIME_REGION_H
