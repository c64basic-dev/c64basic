#ifndef COMMON_FILENAME_H
#define COMMON_FILENAME_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include "io.h"
#include <runtime.h>
#include <stdbool.h>


// Finding programs for LOAD by their names, as described for the user in
// etc/filenames.txt. The names are parsed by the runtime (filespec.h), as
// the disk needs that while a program runs


// Open a program for reading in binary mode, looking for it as described in
// etc/filenames.txt. A relative name is looked up in 'dir', which is empty
// for the working directory, and otherwise ends with a directory separator.
// Returns false if no file was found; other errors are reported by io_open().
// The path of the file found stays valid after the file is closed
bool fspec_open(io_file* file, const file_spec* spec, char_range dir);


#endif // COMMON_FILENAME_H
