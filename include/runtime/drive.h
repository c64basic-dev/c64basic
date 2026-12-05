#ifndef RUNTIME_DRIVE_H
#define RUNTIME_DRIVE_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "filespec.h"
#include "types.h"
#include "util.h"


// The drive interface: all the C64 layer of the disk knows of a disk, as
// described in etc/disk.txt. A backend for each kind of disk is behind it;
// for now there is one, a native directory. It moves characters, code points
// as in strings, not bytes, as only a backend knows whether a file is text
// or bytes; and its errors are codes of the 1541 already


// Codes of the error channel of the 1541 that a drive gives
#define DOS_OK              0
#define DOS_SCRATCHED       1
#define DOS_READ_ERROR      21
#define DOS_WRITE_ERROR     25
#define DOS_WRITE_PROTECT   26
#define DOS_SYNTAX_COMMAND  31
#define DOS_SYNTAX_NAME     33
#define DOS_WRITE_FILE_OPEN 60
#define DOS_FILE_NOT_OPEN   61
#define DOS_NOT_FOUND       62
#define DOS_EXISTS          63
#define DOS_TYPE_MISMATCH   64
#define DOS_DISK_FULL       72
#define DOS_VERSION         73
#define DOS_NOT_READY       74


// Not a code of the 1541: a character above 255 was written to a file of
// bytes, which a C64 program cannot do, so it is a BASIC error
#define DOS_NOT_BYTE        256


// What drive_ops.read gives at the end of a file
#define DRIVE_END           (-1)


// A disk, and a file open on it. A backend has its own of each, which begin
// with these
typedef struct drive drive;
typedef struct drive_file drive_file;


// What a backend does
typedef struct {
    // Open the file 'spec' names, without its "@", prefix and suffixes, of
    // 'type' ('P', 'S' or 'U', or '\0' for any when reading), for 'mode'
    // ('R', 'W' or 'A'), replacing a file there if 'replace'. Gives the file
    // in '*file', or a code of the 1541
    int (*open)(drive* disk, const file_spec* spec, char type, char mode, bool replace,
                drive_file** file);

    // The next character of 'file', DRIVE_END at its end, or the negative of
    // a code of the 1541
    int32_t (*read)(drive_file* file);

    // Write the character 'ch' to 'file'. Gives a code of the 1541, or
    // DOS_NOT_BYTE
    int (*write)(drive_file* file, uint32_t ch);

    // Close 'file', which is freed. Gives a code of the 1541, as writing the
    // last of it may fail
    int (*close)(drive_file* file);

    // Scratch the file 'spec' names, of its type, or any if '\0'. Gives the
    // number of files scratched in '*count', 0 or 1, and a code of the 1541
    int (*scratch)(drive* disk, const file_spec* spec, size_t* count);

    // Rename the file 'old' names to 'new_name'. Gives a code of the 1541
    int (*rename)(drive* disk, const file_spec* new_name, const file_spec* old);
} drive_ops;


struct drive {
    const drive_ops* ops;
};


struct drive_file {
    drive*  disk;
    char    type;   // 'P', 'S', 'U' or 'L', as the file was found or made
};


// A disk that is the native directory 'path', '.' for the working directory
RT_EXTERN drive* dir_drive_new(const char* path);


// Free a disk made by dir_drive_new(); its files must be closed
RT_EXTERN void dir_drive_free(drive* disk);


#endif // RUNTIME_DRIVE_H
