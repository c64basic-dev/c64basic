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
// described in doc/disk.txt. A backend for each kind of disk is behind it;
// for now there is one, a native directory. It moves characters, code points
// as in strings, not bytes, as only a backend knows whether a file is text
// or bytes; and its errors are codes of the 1541 already


// Codes of the error channel of the 1541 that a drive gives
#define DOS_OK              0
#define DOS_SCRATCHED       1
#define DOS_READ_ERROR      21
#define DOS_WRITE_ERROR     25
#define DOS_WRITE_PROTECT   26
#define DOS_SYNTAX_PATTERN  30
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


// A file as the directory of a disk shows it
typedef struct {
    char*       name;       // In UTF-8: the name a program opens it by
    char        type;       // 'P', 'S', 'U' or 'L', or 'D' for DEL
    uint64_t    blocks;     // Its size, in blocks of 254 bytes
    bool        locked;     // It cannot be written ("<")
    bool        open;       // It is being written, a splat file ("*")
} drive_entry;


// The directory of a disk, as drive_ops.directory gives it; what it holds
// is allocated, and freed with drive_directory_free()
typedef struct {
    char*           name;       // The name of the disk, in UTF-8
    char*           id;         // Its ID and format, as "00 2A", in UTF-8
    drive_entry*    entries;    // In the order of the disk: sorted by name,
    size_t          count;      // as strcmp() does, for a directory
    uint64_t        free;       // Blocks free
} drive_directory;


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

    // The directory of the disk, in '*dir', all its files. Gives a code of
    // the 1541; '*dir' is empty if it is not DOS_OK
    int (*directory)(drive* disk, drive_directory* dir);
} drive_ops;


struct drive {
    const drive_ops* ops;
};


struct drive_file {
    drive*  disk;
    char    type;   // 'P', 'S', 'U' or 'L', as the file was found or made
};


// Free what 'dir' holds, and make it empty
RT_EXTERN void drive_directory_free(drive_directory* dir);


// Sort the entries of 'dir' by name, as strcmp() does
RT_EXTERN void drive_directory_sort(drive_directory* dir);


// A disk that is the native directory 'path', '.' for the working
// directory; read-only if 'read_only', so every change is "26,WRITE PROTECT
// ON"
RT_EXTERN drive* dir_drive_new(const char* path, bool read_only);


// A file of an embedded disk: its name in the directory it was taken from,
// and its bytes, as they were there
typedef struct {
    const char*             name;
    const unsigned char*    data;   // NULL if 'size' is 0
    size_t                  size;
} drive_static_file;


// A disk in the memory, an embedded directory named 'name' that holds the
// 'count' files of 'files', which must stay where they are. It works as a
// native directory with those files does, and holds nothing else. If
// 'read_only', the files are read where they are; otherwise a file is
// copied when it is changed, and changes are lost when the program ends
RT_EXTERN drive* mem_drive_new(const char* name, const drive_static_file* files, size_t count,
                               bool read_only);


// Free a disk made by dir_drive_new() or mem_drive_new(); its files must be
// closed
RT_EXTERN void dir_drive_free(drive* disk);


// A file of an embedded disk image, as its directory has it
typedef struct {
    const char*             name;   // In UTF-8, as the PETSCII of its name
    char                    type;   // 'P', 'S', 'U', 'L' or 'D', or '\0' for an
                                    // entry with no file, which a new one takes
    bool                    locked; // "<"
    bool                    closed; // Not a splat file
    uint16_t                blocks; // As its directory says
    const unsigned char*    data;   // Its bytes, NULL if 'size' is 0
    size_t                  size;
} drive_image_file;


// An embedded disk image, as its directory has it
typedef struct {
    const char*                 name;   // The name of the disk, in UTF-8
    const char*                 id;     // Its ID and format, as "00 2A"
    uint16_t                    free;   // Blocks free
    const drive_image_file*     files;  // In the order of its directory
    size_t                      count;
} drive_image;


// A disk in the memory, the embedded image 'image', which must stay where
// it is. It works as a 1541 with that disk does: names are compared as they
// are, without extensions, and every file is bytes. If 'read_only', the
// files are read where they are; otherwise a file is copied when it is
// changed, and changes are lost when the program ends
RT_EXTERN drive* image_drive_new(const drive_image* image, bool read_only);


// Free a disk made by image_drive_new(); its files must be closed
RT_EXTERN void image_drive_free(drive* disk);


// Read the .d64 image of 'size' bytes at 'bytes' into '*image', whose names
// and data are allocated, and freed with d64_image_free(). False, with what
// is wrong in '*problem', if it is not an image of a 1541 disk or is broken
RT_EXTERN bool d64_read(const unsigned char* bytes, size_t size, drive_image* image,
                        const char** problem);


// Free what d64_read() allocated
RT_EXTERN void d64_image_free(drive_image* image);


// The name 'name', in UTF-8, in PETSCII as a 1541 keeps it: at most 16
// characters, in '*out' and '*len'. False if a character has no PETSCII
RT_EXTERN bool d64_petscii_name(char_range name, unsigned char out[16], size_t* len);


// A disk that is the .d64 image 'path', read when the disk is made and
// written again whenever it is changed, so it holds what a program wrote;
// read-only if 'read_only'. It works as a 1541 with that disk does, as an
// embedded image does; a file is written in free blocks, not always where a
// 1541 would put it, and the rest of the image is kept as it is. If the
// image cannot be read, the disk is "74,DRIVE NOT READY"
RT_EXTERN drive* d64_drive_new(const char* path, bool read_only);


// Free a disk made by d64_drive_new(); its files must be closed
RT_EXTERN void d64_drive_free(drive* disk);


// Call 'each' for every file in the native directory 'dir' that an
// embedded disk takes: the plain files, not hidden ones, as the directory
// of a disk shows them; with its name and size. False if 'dir' cannot be
// read
RT_EXTERN bool dir_embedded_files(const char* dir,
                                  void (*each)(void* user, const char* name, uint64_t size),
                                  void* user);


// The name of a disk that is the native directory 'dir': the last part of
// its path, or of the working directory for "."; allocated
RT_EXTERN char* dir_disk_name_of(const char* dir);


#endif // RUNTIME_DRIVE_H
