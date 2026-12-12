#ifndef RUNTIME_FILESPEC_H
#define RUNTIME_FILESPEC_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include <stdbool.h>
#include "chars.h"
#include "types.h"
#include "util.h"


// File names as given to LOAD and the like, as described for the user in
// doc/filenames.txt: a CBM name, such as "0:DEL2,P", or a native path, such
// as "games/del2.bas"


// Kind of file name
typedef enum {
    fspec_cbm,
    fspec_native,
} fspec_kind;


// A file name split into its parts. 'name' points into the text given to
// fspec_parse()
typedef struct {
    fspec_kind kind;
    char_range name;    // CBM name without prefix and suffixes, or native path
    bool       replace; // "@" in the prefix of a CBM name
    char       type;    // 'P', 'S', 'U' or 'L', or '\0' if not given
    char       mode;    // 'R', 'W', 'A' or 'M', or '\0' if not given
} file_spec;


// Result of fspec_parse()
typedef enum {
    fspec_ok,
    fspec_empty,        // No name
    fspec_colon,        // ':' where it does not belong
    fspec_nul,          // '\0' in the name
    fspec_bad_suffix,   // Unknown type or mode, or too many suffixes
} fspec_result;


// Split a file name into its parts, as for LOAD
RT_EXTERN fspec_result fspec_parse(file_spec* spec, char_range text);


// Split a file name into its parts, as for a file on disk: a native path may
// end in a type, or a type and a mode, too, each a single letter after a ','
RT_EXTERN fspec_result fspec_parse_disk(file_spec* spec, char_range text);


// Description of a problem found by fspec_parse(), for messages to the user
RT_EXTERN const char* fspec_problem(fspec_result result);


#endif // RUNTIME_FILESPEC_H
