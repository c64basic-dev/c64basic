#include <common/io.h>
#include <common/message.h>
#include <runtime.h>
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>


// The bits of a mode that select the mode string for fopen() and freopen()
#define FOPEN_BITS (io_reading | io_writing | io_binary)


// Maps the FOPEN_BITS of a mode to the mode string; NULL if not supported
static const char* modes[FOPEN_BITS + 1] = {
    NULL,   // closed
    "r",    // reading
    "w",    // writing
    NULL,   // reading | writing
    NULL,   // binary
    "rb",   // reading | binary
    "wb",   // writing | binary
    NULL,   // reading | writing | binary
};


// Mode string for 'mode'
static const char* mode_string(io_mode mode)
{
    const char* str = modes[mode & FOPEN_BITS];
    assert(str);
    return str;
}


// Close without checking for errors, as part of handling another one
static void close_quietly(io_file* file)
{
    if (file->fp) {
        fclose(file->fp);
    }
    file->mode = io_closed;
    file->fp = NULL;
}


// Close the file and report an error, with the reason in errno if set. The
// reason is taken before closing, which may change errno
NORETURN static void io_error(io_file* file, const char* doing)
{
    const char* why = errno ? strerror(errno) : NULL;
    close_quietly(file);
    if (why) {
        msg_error("Error $Z \"$Z\": $Z", doing, file->path, why);
    } else {
        msg_error("Error $Z \"$Z\"", doing, file->path);
    }
}


// Report an error opening the file in 'mode'
NORETURN static void io_open_error(io_file* file, io_mode mode)
{
    io_error(file, (mode & io_writing) ? "creating" : "opening");
}


// Report an error reading or writing the file
NORETURN static void io_rw_error(io_file* file)
{
    io_error(file, (file->mode & io_writing) ? "writing" : "reading");
}


// Report an error if 'file' is in error
static void io_rw_check(io_file* file)
{
    if (ferror(file->fp)) {
        io_rw_error(file);
    }
}


// Error checking wrapper for fopen(). Returns true when the file is open, or
// when 'mode' is io_closed. With io_missing_ok, a file that does not exist
// is not an error: the file stays closed and false is returned.
// errno is not set by fopen() according to the C standard, but it is by
// POSIX and by the Microsoft CRT, and ENOENT is defined by both
bool io_open(io_file* file, const char* path, io_mode mode)
{
    file->path = path;
    file->mode = io_closed;
    file->fp = NULL;
    if (mode == io_closed) {
        return true;
    }
    errno = 0;
    file->fp = fopen(path, mode_string(mode));
    if (file->fp == NULL) {
        if ((mode & io_missing_ok) && errno == ENOENT) {
            return false;
        }
        io_open_error(file, mode);
    }
    file->mode = mode & ~(io_mode)io_missing_ok;
    return true;
}


// Error checking wrapper for fclose()
// This function does nothing if the file is not open. This is
// like free() that accepts a NULL pointer. It means that is
// can be safely called in error handling code, and after an
// error, which has closed the file already.
void io_close(io_file* file)
{
    if (file && file->fp) {
        errno = 0;
        int failed = fclose(file->fp);
        file->fp = NULL;
        if (failed) {
            io_error(file, "closing");
        }
        file->mode = io_closed;
    }
}


// Error checking wrapper for freopen()
// If the file is not already open, it is opened using io_open()
void io_reopen(io_file* file, io_mode mode)
{
    if (file->fp == NULL) {
        io_open(file, file->path, mode & ~(io_mode)io_missing_ok);
    } else {
        errno = 0;
        file->mode = mode & ~(io_mode)io_missing_ok;
        file->fp = freopen(file->path, mode_string(mode), file->fp);
        if (file->fp == NULL) {
            // freopen() has closed the original stream
            io_open_error(file, mode);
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
    assert(file->mode & io_binary);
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
        close_quietly(file);
        msg_error("Error reading \"$Z\": unexpected end-of-file", file->path);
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
        msg_error("Error deleting \"$Z\": $Z", path, strerror(errno));
    }
}
