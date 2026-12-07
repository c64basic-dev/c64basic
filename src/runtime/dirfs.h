#ifndef RUNTIME_DIRFS_H
#define RUNTIME_DIRFS_H

#include <runtime/drive.h>
#include <runtime/util.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>


// The file system under a disk that is a directory (dirdrive.c): the native
// file system, or one in the memory (memfs.c), which an embedded disk is.
// So the rules for names, text and bytes, replacing and the rest are the
// same for both. A failure sets errno, as the native file system does, as
// dirdrive.c gives the code of the 1541 from it


// What a name is
typedef enum {
    dir_none,       // Nothing
    dir_file_kind,  // A file, or a link to one
    dir_dir_kind,   // A directory
    dir_other,      // Anything else
} dir_kind;


// What the file system does. 'fs' is the file system, and 'stream' a file
// open on it
typedef struct {
    // What 'path' is, following links
    dir_kind (*kind)(void* fs, const char* path);

    // Whether 'path' itself, not what a link points to, may be scratched: a
    // file or a link, never a directory
    bool (*may_scratch)(void* fs, const char* path);

    // Open 'path' to read ('r'), to write a new file or one made empty
    // ('w'), or to append ('a'); NULL if it cannot be
    void* (*open)(void* fs, const char* path, char mode);

    // The next byte of 'stream', or -1 at its end or an error
    int (*get)(void* stream);

    // Whether reading 'stream' failed
    bool (*failed)(void* stream);

    // Write 'len' bytes to 'stream'; false if they cannot be
    bool (*put)(void* stream, const char* bytes, size_t len);

    // Close 'stream'; false if what was written cannot be kept
    bool (*close)(void* stream);

    // Give the file 'from' the name 'to', replacing a file there
    bool (*rename)(void* fs, const char* from, const char* to);

    // Remove the file 'path'
    bool (*remove)(void* fs, const char* path);

    // Call 'each' for every plain file in the directory 'dir', with its
    // name, its size, and whether it cannot be written; false if the
    // directory cannot be read
    bool (*list)(void* fs, const char* dir,
                 void (*each)(void* user, const char* name, uint64_t size, bool locked),
                 void* user);

    // The bytes free for files in the directory 'dir'
    uint64_t (*free_bytes)(void* fs, const char* dir);

    // Free 'fs', or NULL if it is not freed
    void (*free)(void* fs);
} dir_fs_ops;


// The native file system
RT_EXTERN const dir_fs_ops* dir_native_fs(void);


// A file system in the memory, holding the 'count' files of 'files' to begin
// with, which it reads where they are until they are changed; freed by its
// 'free'
RT_EXTERN void* mem_fs_new(const drive_static_file* files, size_t count);
RT_EXTERN const dir_fs_ops* mem_fs_ops(void);


// A disk that is a directory on the file system 'fs' of 'ops': 'path' as
// for dir_drive_new(); 'name' the name of the disk, or NULL for the last
// part of 'path'; read-only if 'read_only'. dir_drive_free() frees 'fs'
// with ops->free
RT_EXTERN drive* dir_drive_on(const dir_fs_ops* ops, void* fs, const char* path,
                              const char* name, bool read_only);


#endif // RUNTIME_DIRFS_H
