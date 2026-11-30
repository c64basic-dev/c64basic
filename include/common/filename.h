#ifndef COMMON_FILENAME_H
#define COMMON_FILENAME_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include "io.h"
#include <runtime.h>
#include <stdbool.h>


// File names as given to LOAD and the like, as described for the user in
// etc/filenames.txt: a CBM name, such as "0:DEL2,P", or a native path, such
// as "games/del2.bas"


// Kind of file name
typedef enum {
    fname_cbm,
    fname_native,
} fname_kind;


// A file name split into its parts. 'name' points into the text given to
// fspec_parse()
typedef struct {
    fname_kind kind;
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


// Split a file name into its parts
fspec_result fspec_parse(file_spec* spec, char_range text);


// Description of a problem found by fspec_parse(), for messages to the user
const char* fspec_problem(fspec_result result);


// Open a program for reading in binary mode, looking for it as described in
// etc/filenames.txt. A relative name is looked up in 'dir', which is empty
// for the working directory, and otherwise ends with a directory separator.
// Returns false if no file was found; other errors are reported by io_open().
// The path of the file found stays valid after the file is closed
bool open_program(io_file* file, const file_spec* spec, char_range dir);


#endif // COMMON_FILENAME_H
