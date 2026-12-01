#ifndef RUNTIME_ALLOC_H
#define RUNTIME_ALLOC_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "util.h"
#include <stddef.h>
#include <stdint.h>


// Type-safe allocation
#define xmalloc_object(type)     ((type*)xmalloc(sizeof(type)))
#define xmalloc_array(type, num) ((type*)xmalloc(alloc_mul(num, sizeof(type))))
#define xcalloc_object(type)     ((type*)xcalloc(1, sizeof(type)))
#define xcalloc_array(type, num) ((type*)xcalloc((num), sizeof(type)))


// Terminate!
NORETURN RT_EXTERN void out_of_memory(void);


// Helper for eg. xmalloc_array(): a * b, but out of memory if it overflows.
// 'b' is usually a sizeof, so the compiler does the division
static inline size_t alloc_mul(size_t a, size_t b)
{
    if (b != 0 && a > SIZE_MAX / b) {
        out_of_memory();
    }
    return a * b;
}


// Error handling wrappers
RT_EXTERN void* xmalloc(size_t size);
RT_EXTERN void* xcalloc(size_t num, size_t size);
RT_EXTERN void* xrealloc(void* ptr, size_t size);
RT_EXTERN void xfree(void* ptr);


#endif // RUNTIME_ALLOC_H
