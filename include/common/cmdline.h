#ifndef COMMON_CMDLINE_H
#define COMMON_CMDLINE_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include "cbuffer.h"
#include <stdbool.h>


// Command line parsing
bool cmdline_more(void);
bool cmdline_option(void);
const char* cmdline_shift(void);
size_t cmdline_rest(char_buffer* buf);


#endif // COMMON_CMDLINE_H
