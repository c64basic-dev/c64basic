#ifndef COMMON_INIT_H
#define COMMON_INIT_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include "message.h"
#include "petscii.h"
#include <setjmp.h>
#include <stdbool.h>


// Global data ...
typedef struct {
    bool             interactive;
    jmp_buf          on_error;  // Where an error goes when interactive
    msg_data         msg;
    petscii_settings petscii;
    char_buffer      basic_file;    // Contents of the file load_basic() reads
} common_globals;


// ... and here they are
extern common_globals common;


// Initialize module
void init_common(void);


#endif // COMMON_INIT_H
