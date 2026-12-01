#ifndef COMMON_PROGRAM_H
#define COMMON_PROGRAM_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include "cbuffer.h"
#include "filename.h"
#include <runtime.h>
#include <stdbool.h>


// Loading BASIC programs from files


// Read a BASIC program into 'buf', looking for it as fspec_open() does.
// A program saved on a Commodore 64 is converted to text; any other file is
// taken as text as it is. Returns false if no file was found. If 'path' is
// not NULL, it is set to the path of the file found, which stays valid
bool program_load(char_buffer* buf, const file_spec* spec, char_range dir,
                  const char** path);


#endif // COMMON_PROGRAM_H
