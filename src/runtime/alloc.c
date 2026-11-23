#include <runtime/alloc.h>
#include <runtime/error.h>
#include <stddef.h>
#include <stdlib.h>


// Terminate!
void out_of_memory(void)
{
    panic("Out of memory");
}


// Safe wrapper for malloc()
void* xmalloc(size_t size)
{
    void* ptr = malloc(size);
    if (ptr == NULL && size) {
        out_of_memory();
    }
    return ptr;
}


// Safe wrapper for calloc()
void* xcalloc(size_t num, size_t size)
{
    void* ptr = calloc(num, size);
    if (ptr == NULL && num && size) {
        out_of_memory();
    }
    return ptr;
}


// Safe wrapper for realloc()
void* xrealloc(void* ptr, size_t size)
{
    ptr = realloc(ptr, size);
    if (ptr == NULL && size) {
        out_of_memory();
    }
    return ptr;
}


// Used only for symmetry with xmalloc() and friends
void xfree(void* ptr)
{
    free(ptr);
}
