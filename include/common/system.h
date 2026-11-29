#ifndef COMMON_SYSTEM_H
#define COMMON_SYSTEM_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

// NOTE:
// These #include's will probably disappear. Because Codium and clangd needs
// to see eg. #include <stdlib.h> directly in the source files where <stdlib.h>
// is referenced, it does not seem to make sense here.
#include <assert.h>
#include <ctype.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#endif // COMMON_SYSTEM_H
