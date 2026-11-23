#include <testing.h>

#include <stdio.h>
#include <stdlib.h>


// Report a failed check and terminate the driver
void testing_failed(const char* file, int line, const char* expr)
{
    fprintf(stderr, "%s:%d: bug: %s\n", file, line, expr);
    exit(EXIT_FAILURE);
}
