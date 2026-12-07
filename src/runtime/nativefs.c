#include "features.h"   // IWYU pragma: keep (must come first)

#include <runtime/alloc.h>
#include <runtime/drive.h>
#include <runtime/util.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "dirfs.h"

#ifdef _WIN32
    #include <direct.h>
    #include <io.h>
    #include <windows.h>
#else
    #include <dirent.h>
    #include <sys/statvfs.h>
    #include <unistd.h>
#endif


// The native file system under a disk that is a directory (dirfs.h). A
// stream is a FILE


static dir_kind native_kind(void* fs, const char* path)
{
    (void)fs;
#ifdef _WIN32
    struct _stat info;
    if (_stat(path, &info) != 0) {
        return dir_none;
    }
    return (info.st_mode & _S_IFDIR) ? dir_dir_kind
         : (info.st_mode & _S_IFREG) ? dir_file_kind : dir_other;
#else
    struct stat info;
    if (stat(path, &info) != 0) {
        return dir_none;
    }
    return S_ISDIR(info.st_mode) ? dir_dir_kind
         : S_ISREG(info.st_mode) ? dir_file_kind : dir_other;
#endif
}


static bool native_may_scratch(void* fs, const char* path)
{
#ifdef _WIN32
    return native_kind(fs, path) == dir_file_kind;
#else
    (void)fs;
    struct stat info;
    if (lstat(path, &info) != 0) {
        return false;
    }
    return S_ISREG(info.st_mode) || S_ISLNK(info.st_mode);
#endif
}


static void* native_open(void* fs, const char* path, char mode)
{
    (void)fs;
    return fopen(path, mode == 'w' ? "wb" : mode == 'a' ? "ab" : "rb");
}


static int native_get(void* stream)
{
    int ch = fgetc((FILE*)stream);
    return ch == EOF ? -1 : ch;
}


static bool native_failed(void* stream)
{
    return ferror((FILE*)stream) != 0;
}


static bool native_put(void* stream, const char* bytes, size_t len)
{
    return fwrite(bytes, 1, len, (FILE*)stream) == len;
}


static bool native_close(void* stream)
{
    return fclose((FILE*)stream) == 0;
}


static bool native_rename(void* fs, const char* from, const char* to)
{
    (void)fs;
#ifdef _WIN32
    remove(to);     // rename() does not replace on Windows
#endif
    return rename(from, to) == 0;
}


static bool native_remove(void* fs, const char* path)
{
    (void)fs;
    return remove(path) == 0;
}


// Call 'each' for 'name' in the directory 'dir', if it is a plain file
static void native_entry(const char* dir, const char* name,
                         void (*each)(void* user, const char* name, uint64_t size, bool locked),
                         void* user)
{
    size_t dir_len = strlen(dir);
    size_t name_len = strlen(name);
    char* path = (char*)xmalloc(dir_len + 1 + name_len + 1);
    memcpy(path, dir, dir_len);
    path[dir_len] = '/';
    memcpy(path + dir_len + 1, name, name_len + 1);
#ifdef _WIN32
    struct _stat info;
    bool plain = _stat(path, &info) == 0 && (info.st_mode & _S_IFREG);
    bool locked = plain && _access(path, 2) != 0;
#else
    struct stat info;
    bool plain = stat(path, &info) == 0 && S_ISREG(info.st_mode);
    bool locked = plain && access(path, W_OK) != 0;
#endif
    if (plain) {
        each(user, name, (uint64_t)info.st_size, locked);
    }
    xfree(path);
}


static bool native_list(void* fs, const char* dir,
                        void (*each)(void* user, const char* name, uint64_t size, bool locked),
                        void* user)
{
    (void)fs;
#ifdef _WIN32
    size_t len = strlen(dir);
    char* pattern = (char*)xmalloc(len + 3);
    memcpy(pattern, dir, len);
    memcpy(pattern + len, "\\*", 3);
    WIN32_FIND_DATAA found;
    HANDLE handle = FindFirstFileA(pattern, &found);
    xfree(pattern);
    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }
    do {
        native_entry(dir, found.cFileName, each, user);
    } while (FindNextFileA(handle, &found));
    FindClose(handle);
#else
    DIR* stream = opendir(dir);
    if (!stream) {
        return false;
    }
    for (struct dirent* found = readdir(stream); found; found = readdir(stream)) {
        native_entry(dir, found->d_name, each, user);
    }
    closedir(stream);
#endif
    return true;
}


static uint64_t native_free_bytes(void* fs, const char* dir)
{
    (void)fs;
#ifdef _WIN32
    ULARGE_INTEGER avail;
    if (GetDiskFreeSpaceExA(dir, &avail, NULL, NULL)) {
        return (uint64_t)avail.QuadPart;
    }
#else
    struct statvfs info;
    if (statvfs(dir, &info) == 0) {
        return (uint64_t)info.f_bavail * (uint64_t)info.f_frsize;
    }
#endif
    return 0;
}


static const dir_fs_ops native_ops = {
    native_kind, native_may_scratch, native_open, native_get, native_failed, native_put,
    native_close, native_rename, native_remove, native_list, native_free_bytes, NULL
};


RT_STATIC const dir_fs_ops* dir_native_fs(void)
{
    return &native_ops;
}


RT_STATIC char* dir_disk_name_of(const char* dir)
{
    char buffer[4096];
    const char* path = dir;
    if (strcmp(dir, ".") == 0) {
#ifdef _WIN32
        if (_getcwd(buffer, (int)sizeof(buffer))) {
#else
        if (getcwd(buffer, sizeof(buffer))) {
#endif
            path = buffer;
        }
    }
    size_t end = strlen(path);
    while (end > 1 && (path[end - 1] == '/' || path[end - 1] == '\\')) {
        --end;
    }
    size_t begin = end;
    while (begin > 0 && path[begin - 1] != '/' && path[begin - 1] != '\\') {
        --begin;
    }
    char* name = (char*)xmalloc(end - begin + 1);
    memcpy(name, path + begin, end - begin);
    name[end - begin] = '\0';
    return name;
}
