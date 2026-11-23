#include <common/io.h>
#include <runtime/error.h>
#include <assert.h>
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>


// Maps an io_mode to mode string used with fopen() and freopen()
static const char* modes[io_mode_count] = {
    NULL,
    "r",
    "rb",
    "w",
    "wb",
};


// Terminate with error message
static void io_error(io_file* file, const char* doing)
{
    const char* why = errno ? strerror(errno) : NULL;
    if (why) {
        panic("Error $Z \"$Z\": $Z", doing, file->path, why);
    } else {
        panic("Error $Z \"$Z\"", doing, file->path);
    }
}


// Terminate with error message relating to file opening
static void io_open_error(io_file* file)
{
    static const char* doing[io_mode_count] = {
        NULL,
        "opening",
        "opening",
        "creating",
        "creating",
    };
    io_error(file, doing[file->mode]);
}


// Terminate with error message relating to read/write
static void io_rw_error(io_file* file)
{
    static const char* doing[io_mode_count] = {
        NULL,
        "reading",
        "reading",
        "writing",
        "writing",
    };
    io_error(file, doing[file->mode]);
}


// Terminate if 'file' is in error
static void io_rw_check(io_file* file)
{
    if (ferror(file->fp)) {
        io_rw_error(file);
    }
}


// Error checking wrapper for fopen()
void io_open(io_file* file, const char* path, io_mode mode)
{
    file->path = path;
    file->mode = mode;
    if (mode == io_closed) {
        file->fp = NULL;
    } else {
        errno = 0;
        file->fp = fopen(path, modes[mode]);
        if (file->fp == NULL) {
            io_open_error(file);
        }
    }
}


// Error checking wrapper for fclose()
// This function does nothing if the file is not open. This is
// like free() that accepts a NULL pointer. It means that is
// can be safely called in error handling code.
void io_close(io_file* file)
{
    if (file && file->fp) {
        errno = 0;
        if (fclose(file->fp)) {
            io_rw_error(file);
        }
        file->mode = io_closed;
        file->fp = NULL;
    }
}


// Error checking wrapper for freopen()
// If the file is not already open, it is opened using io_open()
void io_reopen(io_file* file, io_mode mode)
{
    if (file->fp == NULL) {
        io_open(file, file->path, mode);
    } else {
        errno = 0;
        file->mode = mode;
        file->fp = freopen(file->path, modes[mode], file->fp);
        if (file->fp == NULL) {
            io_open_error(file);
        }
    }
}


// Seek to beginning of file
void io_seek_begin(io_file* file)
{
    errno = 0;
    if (fseek(file->fp, 0, SEEK_SET)) {
        io_rw_error(file);
    }
}


// Seek to end of file
void io_seek_end(io_file* file)
{
    errno = 0;
    if (fseek(file->fp, 0, SEEK_END)) {
        io_rw_error(file);
    }
}


// Get current file position
// File needs to be open in binary mode
size_t io_tell(io_file* file)
{
    assert(file->mode == io_read_bin || file->mode == io_write_bin);
    errno = 0;
    long told = ftell(file->fp);
    if (told == -1) {
        io_rw_error(file);
    }
    unsigned long ofs = told;
    assert(sizeof(size_t) >= sizeof(ofs));
    return ofs;
}


// Error checking wrapper for fread()
size_t io_read(io_file* file, void* data, size_t size)
{
    errno = 0;
    size_t n = fread(data, 1, size, file->fp);
    io_rw_check(file);
    return n;
}


// Error checking wrapper for fread(). It also ensures that the read
// is not incomplete. This means that the return value will always
// be 'size'
size_t io_read_exact(io_file* file, void* data, size_t size)
{
    size_t n = io_read(file, data, size);
    if (n < size) {
        panic("Error reading \"$Z\": unexpected end-of-file", file->path);
    }
    return n;
}


// Error checking wrapper for fwrite().
size_t io_write(io_file* file, const void* data, size_t size)
{
    errno = 0;
    size_t n = fwrite(data, 1, size, file->fp);
    io_rw_check(file);
    return n;
}


// Error checking wrapper for remove()
void io_remove(const char* path)
{
    errno = 0;
    if (remove(path)) {
        panic("Error deleting \"$Z\": $Z", path, strerror(errno));
    }
}
