#ifndef RUNTIME_TYPES_H
#define RUNTIME_TYPES_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include <limits.h>
#include <stddef.h>
#include <stdint.h>


// Magic undefined line number 
#define NO_LINE_NUMBER ((line_number)UINT64_MAX)


// Limits
#define INTEGER_MIN     INT64_MIN
#define INTEGER_MAX     INT64_MAX
#define MAX_CODEPOINT   ((codepoint)0x10FFFFu)


// Representation of a 'bstring' - implemented somewhere else
// The 'bstring' type below is the handle used all over the place
typedef struct bstring_rep_struct bstring_rep;


// Types in BASIC programs
typedef uint32_t     codepoint;     // Limited return value of ASC()
typedef uint64_t     line_number;   // $L specifier in oprint_va()
typedef int64_t      integer;       // $I specifier in oprint_va()
typedef double       floating;      // $F specifier in oprint_va()
typedef bstring_rep* bstring;       // $B specifier in oprint_va()


// Location within BASIC source file, $A specifier in oprint_va()
typedef struct {
    const char* file;
    line_number line;
} location;


#endif // RUNTIME_TYPES_H
