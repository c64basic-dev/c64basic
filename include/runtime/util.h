#ifndef RUNTIME_UTIL_H
#define RUNTIME_UTIL_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include <stdbool.h>
#include <stddef.h>


// Marks function that it does not return (if the compiler supports it)
#ifdef __cplusplus
    #define NORETURN [[noreturn]]
#elif __STDC_VERSION__ >= 201112L
    #define NORETURN _Noreturn
#else
    #define NORETURN
#endif


// Linkage of the functions and variables of the runtime: as usual, unless
// the runtime is embedded in a program as one file, where amalgamate makes
// both 'static'. RT_EXTERN starts a declaration in a header and RT_STATIC
// the definition of the function or variable
#ifndef RT_EXTERN
    #define RT_EXTERN extern
#endif
#ifndef RT_STATIC
    #define RT_STATIC
#endif


// Avoid warning. Use like this: unused(argv)
#define unused(var) (void)(var)


// Get number of elements in fixed size array
#define elements(arr) (sizeof((arr)) / sizeof((arr)[0]))


// Sizes used to write eg. 16*K instead of 16384
#define K (size_t)1024
#define M (K*K)


// Test if 'n' is a non-zero power of two
static inline bool is_power_of_two(size_t n)
{
    return !(n == 0) && !(n & (n - 1));
}


#endif // RUNTIME_UTIL_H
