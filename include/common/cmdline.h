#ifndef COMMON_CMDLINE_H
#define COMMON_CMDLINE_H

#include <common/cbuffer.h>
#include <stdbool.h>


// Command line parsing
bool cmdline_more(void);
bool cmdline_option(void);
const char* cmdline_shift(void);
size_t cmdline_rest(char_buffer* buf);


#endif // COMMON_CMDLINE_H
