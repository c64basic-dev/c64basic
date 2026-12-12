#include <runtime/alloc.h>
#include <runtime/chars.h>
#include <runtime/drive.h>
#include <runtime/filespec.h>
#include <runtime/types.h>
#include <runtime/utf8.h>
#include <runtime/util.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>


// A disk that is an embedded image of a 1541 disk, in the memory, as
// described in doc/disk.txt. It works as a 1541 with that disk does: a name
// is compared as its PETSCII, at most 16 characters, so a lower-case letter
// is the upper-case one, as on a C64 in either character set; a file
// has its type beside its name, not as an extension; every file is bytes;
// the files are in the order of the directory, new ones last; and the
// blocks free are counted, so a disk can be full. A file is read where its
// bytes are given until it is changed; then it is copied


#define IMG_NAME_MAX    16      // Characters of a name on a 1541
#define IMG_ENTRIES_MAX 144     // Files a 1541 has room for


typedef struct img_file img_file;


// A file
struct img_file {
    char*                   name;       // In UTF-8, at most 16 characters
    unsigned char           pet[16];    // The name in PETSCII
    size_t                  pet_len;
    char                    type;       // 'P', 'S', 'U', 'L' or 'D'
    bool                    locked;
    bool                    closed;     // Not a splat file
    uint64_t                blocks;
    const unsigned char*    data;       // Its bytes: given, or 'own'
    size_t                  size;
    unsigned char*          own;        // The bytes once it is changed,
    size_t                  cap;        // otherwise NULL
    int                     open;       // How many are open on it
    bool                    writing;    // One of them writes
    bool                    removed;    // Scratched while open: freed when
                                        // the last of them is closed
    img_file*               replaces;   // When written with "@": the file it
                                        // takes the place of when closed
    img_file*               next;       // In the order of the directory
};


// The disk
typedef struct {
    drive       base;
    img_file*   files;
    char*       name;
    char*       id;
    int64_t     free;       // Blocks free; below 0 if the image said less
                            // than its files take
    bool        read_only;
} img_drive;


// A file open on it
typedef struct {
    drive_file  base;
    img_file*   file;
    size_t      pos;
    bool        writing;
} img_open;


// A copy of 'len' bytes at 'str', with a '\0' after them
static char* img_copy(const char* str, size_t len)
{
    char* copy = (char*)xmalloc(len + 1);
    memcpy(copy, str, len);
    copy[len] = '\0';
    return copy;
}


// The name of 'spec' as a 1541 takes it: at most 16 characters. Allocated
static char* img_name(const file_spec* spec)
{
    size_t len = 0;
    for (size_t count = 0; len < spec->name.len && count < IMG_NAME_MAX; ++count) {
        codepoint code;
        len += utf8_decode_lenient(&code, spec->name.str + len, spec->name.len - len);
    }
    return img_copy(spec->name.str, len);
}


// The blocks 'size' bytes take, at least 1, as a 1541 writes a block for an
// empty file too
static uint64_t img_blocks(size_t size)
{
    uint64_t blocks = size / 254u + (size % 254u != 0);
    return blocks ? blocks : 1;
}


// The file named 'name' on 'disk', compared as PETSCII, or NULL
static img_file* img_find(const img_drive* disk, const char* name)
{
    unsigned char pet[16];
    size_t len;
    if (!d64_petscii_name(range_z(name), pet, &len)) {
        return NULL;
    }
    for (img_file* file = disk->files; file; file = file->next) {
        if (file->type && !file->replaces && file->pet_len == len
            && memcmp(file->pet, pet, len) == 0) {
            return file;
        }
    }
    return NULL;
}


// The number of files on 'disk'
static size_t img_count(const img_drive* disk)
{
    size_t count = 0;
    for (const img_file* file = disk->files; file; file = file->next) {
        count += file->type != '\0';
    }
    return count;
}


static void img_free_file(img_file* file)
{
    xfree(file->name);
    xfree(file->own);
    xfree(file);
}


// Take 'file' out of the directory of 'disk', with its blocks; it is freed
// when nothing is open on it. Its place is kept, as an entry with no file
// that a new file takes, as on a 1541
static void img_unlink(img_drive* disk, img_file* file)
{
    for (img_file** link = &disk->files; *link; link = &(*link)->next) {
        if (*link == file) {
            img_file* hole = (img_file*)xmalloc(sizeof(img_file));
            memset(hole, 0, sizeof(img_file));
            hole->name = img_copy("", 0);
            hole->closed = true;
            hole->next = file->next;
            *link = hole;
            break;
        }
    }
    disk->free += (int64_t)file->blocks;
    if (file->open > 0) {
        file->removed = true;
    } else {
        img_free_file(file);
    }
}


// A new file 'name' of 'type', last in the directory of 'disk'
static img_file* img_add(img_drive* disk, char* name, char type, const unsigned char* data,
                         size_t size, uint64_t blocks)
{
    img_file* file = (img_file*)xmalloc(sizeof(img_file));
    file->name = name;
    if (!d64_petscii_name(range_z(name), file->pet, &file->pet_len)) {
        file->pet_len = 0;      // Never found, as no name in PETSCII is empty
    }
    file->type = type;
    file->locked = false;
    file->closed = true;
    file->blocks = blocks;
    file->data = data;
    file->size = size;
    file->own = NULL;
    file->cap = 0;
    file->open = 0;
    file->writing = false;
    file->removed = false;
    file->replaces = NULL;
    file->next = NULL;
    img_file** link = &disk->files;
    while (*link) {
        link = &(*link)->next;
    }
    *link = file;
    return file;
}


static drive_file* img_new_open(img_drive* disk, img_file* file, bool writing, size_t pos)
{
    img_open* open = (img_open*)xmalloc(sizeof(img_open));
    open->base.disk = &disk->base;
    open->base.type = file->type;
    open->file = file;
    open->pos = pos;
    open->writing = writing;
    ++file->open;
    if (writing) {
        file->writing = true;
        file->closed = false;
    }
    return &open->base;
}


static int img_open_file(drive* base, const file_spec* spec, char type, char mode, bool replace,
                         drive_file** out)
{
    img_drive* disk = (img_drive*)base;
    *out = NULL;
    if (disk->read_only && mode != 'R') {
        return DOS_WRITE_PROTECT;
    }
    char* name = img_name(spec);
    img_file* file = img_find(disk, name);
    if (mode == 'W') {
        unsigned char pet[16];
        size_t pet_len;
        if (!d64_petscii_name(range_z(name), pet, &pet_len)) {
            xfree(name);
            return DOS_SYNTAX_NAME;     // A name a 1541 cannot hold
        }
        if (file && !replace) {
            xfree(name);
            return DOS_EXISTS;
        }
        if (file && file->writing) {
            xfree(name);
            return DOS_WRITE_FILE_OPEN;
        }
        if (img_count(disk) >= IMG_ENTRIES_MAX) {
            xfree(name);
            return DOS_DISK_FULL;
        }
        img_file* added = NULL;
        if (!file) {
            // A new file takes the first entry with no file, as on a 1541
            for (img_file* hole = disk->files; hole && !added; hole = hole->next) {
                if (hole->type == '\0') {
                    added = hole;
                }
            }
        }
        if (added) {
            xfree(added->name);
            added->name = name;
            memcpy(added->pet, pet, pet_len);
            added->pet_len = pet_len;
            added->type = type ? type : 'S';
        } else {
            added = img_add(disk, name, type ? type : 'S', NULL, 0, 0);
        }
        added->replaces = file;
        *out = img_new_open(disk, added, true, 0);
        return DOS_OK;
    }
    xfree(name);
    if (!file) {
        return DOS_NOT_FOUND;
    }
    if (type && file->type != type) {
        return DOS_TYPE_MISMATCH;
    }
    if (file->writing || !file->closed) {
        return DOS_WRITE_FILE_OPEN;
    }
    *out = img_new_open(disk, file, mode == 'A', mode == 'A' ? file->size : 0);
    return DOS_OK;
}


static int32_t img_read(drive_file* base)
{
    img_open* open = (img_open*)base;
    img_file* file = open->file;
    return open->pos < file->size ? file->data[open->pos++] : DRIVE_END;
}


static int img_write(drive_file* base, uint32_t ch)
{
    img_open* open = (img_open*)base;
    img_drive* disk = (img_drive*)open->base.disk;
    img_file* file = open->file;
    if (ch > 255u) {
        return DOS_NOT_BYTE;
    }
    uint64_t need = img_blocks(file->size + 1);
    if (need > file->blocks) {
        if (disk->free < (int64_t)(need - file->blocks)) {
            return DOS_DISK_FULL;
        }
        disk->free -= (int64_t)(need - file->blocks);
        file->blocks = need;
    }
    if (!file->own || file->size == file->cap) {
        size_t cap = file->cap < 256 ? 256 : alloc_mul(file->cap, 2);
        unsigned char* own = (unsigned char*)xmalloc(cap);
        if (file->size > 0) {
            memcpy(own, file->data, file->size);
        }
        xfree(file->own);
        file->own = own;
        file->data = own;
        file->cap = cap;
    }
    file->own[file->size++] = (unsigned char)ch;
    open->pos = file->size;
    return DOS_OK;
}


static int img_close(drive_file* base)
{
    img_open* open = (img_open*)base;
    img_drive* disk = (img_drive*)open->base.disk;
    img_file* file = open->file;
    bool writing = open->writing;
    xfree(open);
    if (writing && !file->removed) {
        file->writing = false;
        file->closed = true;
        if (file->blocks == 0) {
            file->blocks = 1;
            disk->free -= 1;
        }
        // A file written with "@" takes the place of the old one
        img_file* old = file->replaces;
        file->replaces = NULL;
        if (old) {
            for (img_file** link = &disk->files; *link; link = &(*link)->next) {
                if (*link == file) {
                    *link = file->next;
                    break;
                }
            }
            for (img_file** link = &disk->files; *link; link = &(*link)->next) {
                if (*link == old) {
                    file->next = old->next;
                    *link = file;
                    break;
                }
            }
            old->next = NULL;
            disk->free += (int64_t)old->blocks;
            if (old->open > 0) {
                old->removed = true;
            } else {
                img_free_file(old);
            }
        }
    }
    if (--file->open == 0 && file->removed) {
        img_free_file(file);
    }
    return DOS_OK;
}


static int img_scratch(drive* base, const file_spec* spec, size_t* count)
{
    img_drive* disk = (img_drive*)base;
    *count = 0;
    if (disk->read_only) {
        return DOS_WRITE_PROTECT;
    }
    char* name = img_name(spec);
    img_file* file = img_find(disk, name);
    xfree(name);
    if (file && (!spec->type || file->type == spec->type) && !file->writing && !file->locked) {
        img_unlink(disk, file);
        *count = 1;
    }
    return DOS_OK;
}


static int img_rename(drive* base, const file_spec* new_name, const file_spec* old)
{
    img_drive* disk = (img_drive*)base;
    if (disk->read_only) {
        return DOS_WRITE_PROTECT;
    }
    char* from = img_name(old);
    img_file* file = img_find(disk, from);
    xfree(from);
    if (!file) {
        return DOS_NOT_FOUND;
    }
    char* to = img_name(new_name);
    unsigned char pet[16];
    size_t pet_len;
    if (!d64_petscii_name(range_z(to), pet, &pet_len)) {
        xfree(to);
        return DOS_SYNTAX_NAME;
    }
    if (img_find(disk, to)) {
        xfree(to);
        return DOS_EXISTS;
    }
    if (file->writing) {
        xfree(to);
        return DOS_WRITE_FILE_OPEN;
    }
    xfree(file->name);
    file->name = to;
    memcpy(file->pet, pet, pet_len);
    file->pet_len = pet_len;
    return DOS_OK;
}


static int img_directory(drive* base, drive_directory* dir)
{
    img_drive* disk = (img_drive*)base;
    size_t count = img_count(disk);
    dir->name = img_copy(disk->name, strlen(disk->name));
    dir->id = img_copy(disk->id, strlen(disk->id));
    dir->entries = (drive_entry*)xmalloc(alloc_mul(count ? count : 1, sizeof(drive_entry)));
    dir->count = 0;
    for (const img_file* file = disk->files; file; file = file->next) {
        if (file->type == '\0') {
            continue;
        }
        drive_entry* entry = &dir->entries[dir->count++];
        entry->name = img_copy(file->name, strlen(file->name));
        entry->type = file->type;
        entry->blocks = file->blocks;
        entry->locked = file->locked;
        entry->open = !file->closed;
    }
    dir->free = disk->free > 0 ? (uint64_t)disk->free : 0;
    return DOS_OK;
}


static const drive_ops img_ops = {
    img_open_file, img_read, img_write, img_close, img_scratch, img_rename, img_directory
};


RT_STATIC drive* image_drive_new(const drive_image* image, bool read_only)
{
    img_drive* disk = (img_drive*)xmalloc(sizeof(img_drive));
    disk->base.ops = &img_ops;
    disk->files = NULL;
    disk->name = img_copy(image->name, strlen(image->name));
    disk->id = img_copy(image->id, strlen(image->id));
    disk->free = image->free;
    disk->read_only = read_only;
    for (size_t i = 0; i < image->count; ++i) {
        const drive_image_file* given = &image->files[i];
        char* name = img_copy(given->name, strlen(given->name));
        img_file* file = img_add(disk, name, given->type, given->data, given->size,
                                 given->blocks);
        file->locked = given->locked;
        file->closed = given->closed;
    }
    return &disk->base;
}


RT_STATIC void image_drive_free(drive* base)
{
    img_drive* disk = (img_drive*)base;
    while (disk->files) {
        img_file* file = disk->files;
        disk->files = file->next;
        img_free_file(file);
    }
    xfree(disk->name);
    xfree(disk->id);
    xfree(disk);
}
