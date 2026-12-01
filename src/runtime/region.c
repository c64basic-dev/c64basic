#include <runtime/alloc.h>
#include <runtime/chars.h>
#include <runtime/region.h>
#include <runtime/util.h>
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>


// Size of new blocks if the region does not say otherwise
#define DEFAULT_BLOCK_SIZE 1024


// Initialize empty region, 'block_size' 0 means default
RT_STATIC void region_init(mem_region* reg, size_t block_size)
{
    reg->first      = NULL;
    reg->size       = 0;
    reg->free       = 0;
    reg->block_size = block_size;
}


// Allocate zero-initialized block with room for 'size' bytes of data
static mem_block* new_block(size_t size)
{
    size_t total = offsetof(mem_block, aligned) + size;
    if (total < size) {
        out_of_memory();
    }
    return (mem_block*)xcalloc(1, total);
}


// Called by region_alloc() when 'size' is 0 or does not fit in current block
RT_STATIC void* region_alloc_long(mem_region* reg, size_t size)
{
    assert(is_power_of_two(REGION_ALIGNMENT));
    if (size == 0) {
        return NULL;
    }
    size_t aligned = region_align(size);
    if (aligned < size) {
        out_of_memory();
    }
    if (reg->block_size == 0) {
        reg->block_size = DEFAULT_BLOCK_SIZE;
    }
    // Keeps 'free' a multiple of REGION_ALIGNMENT
    size_t block_size = region_align(reg->block_size);

    if (aligned > block_size / 2) {
        // Own block, linked in after the current block, which stays current
        mem_block* block = new_block(aligned);
        if (reg->first) {
            block->next = reg->first->next;
            reg->first->next = block;
        } else {
            // 'size' and 'free' stay 0: it counts as full
            reg->first = block;
        }
        return region_block_data(block);
    }

    mem_block* block = new_block(block_size);
    block->next = reg->first;
    reg->first  = block;
    reg->size   = block_size;
    reg->free   = block_size - aligned;
    return region_block_data(block);
}


// Release all memory, but keep 'block_size' so the region can be reused
RT_STATIC void region_free_all(mem_region* reg)
{
    mem_block* block = reg->first;
    while (block) {
        mem_block* next = block->next;
        xfree(block);
        block = next;
    }
    reg->first = NULL;
    reg->size  = 0;
    reg->free  = 0;
}


// Copy 'len' characters, the memory is zeroed so the nul is already there
RT_STATIC char* region_copy_n(mem_region* reg, const char* str, size_t len)
{
    if (len == SIZE_MAX) {
        out_of_memory();
    }
    char* copy = (char*)region_alloc(reg, len + 1);
    if (len) {
        memcpy(copy, str, len);
    }
    return copy;
}


// Copy nul-terminated string
RT_STATIC char* region_copy_z(mem_region* reg, const char* str)
{
    return region_copy_n(reg, str, strlen(str));
}


// Copy character range
RT_STATIC char* region_copy_r(mem_region* reg, char_range range)
{
    return region_copy_n(reg, range.str, range.len);
}
