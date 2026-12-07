#include <runtime/alloc.h>
#include <runtime/drive.h>
#include <runtime/util.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "dirfs.h"


// A file system in the memory under a disk that is a directory (dirfs.h),
// as an embedded disk is: one directory of files, names as they were in the
// native directory it was taken from, compared exactly. A file is read where
// its bytes are given until it is changed; then it is copied, so a
// read-write embedded disk costs nothing for the files it does not change


typedef struct mem_file mem_file;


// A file
struct mem_file {
    char*                   path;
    const unsigned char*    data;       // Its bytes: given, or 'own'
    size_t                  size;
    unsigned char*          own;        // The bytes once it is changed,
    size_t                  cap;        // otherwise NULL
    int                     streams;    // How many are open on it
    bool                    removed;    // Removed while open: freed when the
                                        // last of them is closed
    mem_file*               next;
};


// The file system
typedef struct {
    mem_file*   files;
} mem_system;


// A file open on it
typedef struct {
    mem_file*   file;
    size_t      pos;
} mem_stream;


static void mem_free_file(mem_file* file)
{
    xfree(file->path);
    xfree(file->own);
    xfree(file);
}


// 'path' without "./" at its beginning, which names the same file
static const char* mem_strip(const char* path)
{
    while ((path[0] == '.' && (path[1] == '/' || path[1] == '\\'))) {
        path += 2;
    }
    return path;
}


// Whether 'path' is in a directory, which there are none of
static bool mem_in_dir(const char* path)
{
    path = mem_strip(path);
    if (strchr(path, '/') || strchr(path, '\\')) {
        errno = ENOENT;
        return true;
    }
    return false;
}


// The file 'path', or NULL with errno ENOENT
static mem_file* mem_find(const mem_system* fs, const char* path)
{
    path = mem_strip(path);
    for (mem_file* file = fs->files; file; file = file->next) {
        if (strcmp(file->path, path) == 0) {
            return file;
        }
    }
    errno = ENOENT;
    return NULL;
}


// A new file 'path' holding 'size' bytes at 'data'
static mem_file* mem_add(mem_system* fs, const char* path, const unsigned char* data, size_t size)
{
    mem_file* file = (mem_file*)xmalloc(sizeof(mem_file));
    path = mem_strip(path);
    size_t len = strlen(path);
    file->path = (char*)xmalloc(len + 1);
    memcpy(file->path, path, len + 1);
    file->data = data;
    file->size = size;
    file->own = NULL;
    file->cap = 0;
    file->streams = 0;
    file->removed = false;
    file->next = fs->files;
    fs->files = file;
    return file;
}


// Take 'file' out of the file system; it is freed when no stream is open on
// it
static void mem_unlink(mem_system* fs, mem_file* file)
{
    for (mem_file** link = &fs->files; *link; link = &(*link)->next) {
        if (*link == file) {
            *link = file->next;
            break;
        }
    }
    if (file->streams > 0) {
        file->removed = true;
    } else {
        mem_free_file(file);
    }
}


// Make the bytes of 'file' its own, with room for 'need' bytes
static void mem_own(mem_file* file, size_t need)
{
    if (file->own && need <= file->cap) {
        return;
    }
    size_t cap = file->cap < 256 ? 256 : file->cap;
    while (cap < need) {
        cap = alloc_mul(cap, 2);
    }
    unsigned char* own = (unsigned char*)xmalloc(cap);
    if (file->size > 0) {
        memcpy(own, file->data, file->size);
    }
    xfree(file->own);
    file->own = own;
    file->data = own;
    file->cap = cap;
}


static dir_kind mem_kind(void* fs, const char* path)
{
    return mem_find((mem_system*)fs, path) ? dir_file_kind : dir_none;
}


static bool mem_may_scratch(void* fs, const char* path)
{
    return mem_find((mem_system*)fs, path) != NULL;
}


static void* mem_open(void* fs_data, const char* path, char mode)
{
    mem_system* fs = (mem_system*)fs_data;
    mem_file* file = mem_find(fs, path);
    if (mode == 'w') {
        if (mem_in_dir(path)) {
            return NULL;
        }
        if (file) {
            mem_unlink(fs, file);
        }
        file = mem_add(fs, path, NULL, 0);
    } else if (!file) {
        return NULL;
    }
    mem_stream* stream = (mem_stream*)xmalloc(sizeof(mem_stream));
    stream->file = file;
    stream->pos = mode == 'a' ? file->size : 0;
    ++file->streams;
    return stream;
}


static int mem_get(void* stream_data)
{
    mem_stream* stream = (mem_stream*)stream_data;
    mem_file* file = stream->file;
    return stream->pos < file->size ? file->data[stream->pos++] : -1;
}


static bool mem_failed(void* stream)
{
    (void)stream;
    return false;
}


// A stream writes only at the end of its file, as it is opened to write a
// new file or to append
static bool mem_put(void* stream_data, const char* bytes, size_t len)
{
    mem_stream* stream = (mem_stream*)stream_data;
    mem_file* file = stream->file;
    mem_own(file, file->size + len);
    memcpy(file->own + file->size, bytes, len);
    file->size += len;
    stream->pos = file->size;
    return true;
}


static bool mem_close(void* stream_data)
{
    mem_stream* stream = (mem_stream*)stream_data;
    mem_file* file = stream->file;
    if (--file->streams == 0 && file->removed) {
        mem_free_file(file);
    }
    xfree(stream);
    return true;
}


static bool mem_rename(void* fs_data, const char* from, const char* to)
{
    mem_system* fs = (mem_system*)fs_data;
    mem_file* file = mem_find(fs, from);
    if (!file || mem_in_dir(to)) {
        return false;
    }
    mem_file* there = mem_find(fs, to);
    if (there == file) {
        return true;
    }
    if (there) {
        mem_unlink(fs, there);
    }
    to = mem_strip(to);
    size_t len = strlen(to);
    char* path = (char*)xmalloc(len + 1);
    memcpy(path, to, len + 1);
    xfree(file->path);
    file->path = path;
    return true;
}


static bool mem_remove(void* fs_data, const char* path)
{
    mem_system* fs = (mem_system*)fs_data;
    mem_file* file = mem_find(fs, path);
    if (!file) {
        return false;
    }
    mem_unlink(fs, file);
    return true;
}


static bool mem_list(void* fs_data, const char* dir,
                     void (*each)(void* user, const char* name, uint64_t size, bool locked),
                     void* user)
{
    (void)dir;
    mem_system* fs = (mem_system*)fs_data;
    for (mem_file* file = fs->files; file; file = file->next) {
        each(user, file->path, (uint64_t)file->size, false);
    }
    return true;
}


// The memory holds whatever is written, so there is no end to the space
static uint64_t mem_free_bytes(void* fs, const char* dir)
{
    (void)fs;
    (void)dir;
    return UINT64_MAX;
}


static void mem_free_system(void* fs_data)
{
    mem_system* fs = (mem_system*)fs_data;
    while (fs->files) {
        mem_file* file = fs->files;
        fs->files = file->next;
        mem_free_file(file);
    }
    xfree(fs);
}


static const dir_fs_ops mem_ops = {
    mem_kind, mem_may_scratch, mem_open, mem_get, mem_failed, mem_put, mem_close,
    mem_rename, mem_remove, mem_list, mem_free_bytes, mem_free_system
};


RT_STATIC const dir_fs_ops* mem_fs_ops(void)
{
    return &mem_ops;
}


RT_STATIC void* mem_fs_new(const drive_static_file* files, size_t count)
{
    mem_system* fs = (mem_system*)xmalloc(sizeof(mem_system));
    fs->files = NULL;
    for (size_t i = count; i-- > 0;) {
        mem_add(fs, files[i].name, files[i].data, files[i].size);
    }
    return fs;
}
