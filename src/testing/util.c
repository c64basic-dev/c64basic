#include <testing.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>


// Report a fatal error and terminate the driver
void testing_panic(const char* format, ...)
{
    if (testing.ego) {
        fputs(testing.ego, stderr);
        fputs(": ", stderr);
    }
    va_list va;
    va_start(va, format);
    vfprintf(stderr, format, va);
    va_end(va);
    fputc('\n', stderr);
    exit(EXIT_FAILURE);
}


// Report that memory is exhausted and terminate the driver
void testing_out_of_memory(void)
{
    testing_panic("Out of memory");
}


// Like calloc() but terminates the driver if memory is exhausted
void* testing_calloc(size_t num, size_t size)
{
    void* ptr = calloc(num, size);
    if (ptr == NULL && size) {
        testing_out_of_memory();
    }
    return ptr;
}
