#ifndef COMMON_IO_H
#define COMMON_IO_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include <stdbool.h>
#include <stdio.h>
#include "cbuffer.h"


// File mode: a combination of the bits below. It is an unsigned rather than
// an enum, because combining enum constants with '|' gives an int, which C++
// does not convert back to an enum
typedef unsigned io_mode;


// Bits of a file mode, and the usual combinations
enum {
    io_closed     = 0,
    io_reading    = 1u << 0,
    io_writing    = 1u << 1,
    io_binary     = 1u << 2,
    io_missing_ok = 1u << 3,    // io_open() returns false if no such file

    io_read_text  = io_reading,
    io_read_bin   = io_reading | io_binary,
    io_write_text = io_writing,
    io_write_bin  = io_writing | io_binary,
};


// Control structure
typedef struct {
    const char* path;
    io_mode     mode;
    FILE*       fp;
} io_file;


// Error checking wrappers around those in <stdio.h>. An error is reported
// with msg_error(), after the file has been closed, so it does not stay open
// when the error goes on at common.on_error
bool io_open(io_file* file, const char* path, io_mode mode);
void io_close(io_file* file);
void io_reopen(io_file* file, io_mode mode);
void io_seek_begin(io_file* file);
void io_seek_end(io_file* file);
size_t io_tell(io_file* file);
size_t io_read(io_file* file, void* data, size_t size);
size_t io_read_exact(io_file* file, void* data, size_t size);
size_t io_write(io_file* file, const void* data, size_t size);
void io_remove(const char* path);


// Make a new directory that no other run has, in the temporary directory of
// the system: $TMPDIR, or /tmp, and on Windows the one GetTempPath() gives.
// Its name begins with 'prefix'. Its path, with a directory separator at the
// end, is put in 'out'
void io_make_temp_dir(char_buffer* out, const char* prefix);


// Remove the empty directory 'path', which may end with a separator
void io_remove_dir(const char* path);


#endif // COMMON_IO_H
