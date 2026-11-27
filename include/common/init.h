#ifndef COMMON_INIT_H
#define COMMON_INIT_H

#include <stdbool.h>
#include <common/alloc.h>


// Global data ...
typedef struct {
    bool        interactive;
    mem_region  permanent;
} common_globals;


// ... and here they are
extern common_globals common;


// Initialize module
void init_common(void);


#endif // COMMON_INIT_H
