#ifndef COMMON_IO_H
#define COMMON_IO_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include <stdio.h>


// File modes
typedef enum {
    io_closed,
    io_read_text,
    io_read_bin,
    io_write_text,
    io_write_bin,
    io_mode_count,
} io_mode;


// Control structure
typedef struct {
    const char* path;
    io_mode     mode;
    FILE*       fp;
} io_file;


// Error checking wrappers around those in <stdio.h>
void io_open(io_file* file, const char* path, io_mode mode);
void io_close(io_file* file);
void io_reopen(io_file* file, io_mode mode);
void io_seek_begin(io_file* file);
void io_seek_end(io_file* file);
size_t io_tell(io_file* file);
size_t io_read(io_file* file, void* data, size_t size);
size_t io_read_exact(io_file* file, void* data, size_t size);
size_t io_write(io_file* file, const void* data, size_t size);
void io_remove(const char* path);


#endif // COMMON_IO_H
