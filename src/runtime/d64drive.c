#include <runtime/alloc.h>
#include <runtime/chars.h>
#include <runtime/drive.h>
#include <runtime/filespec.h>
#include <runtime/petscii.h>
#include <runtime/types.h>
#include <runtime/utf8.h>
#include <runtime/util.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>


// A disk that is a .d64 image while the program runs, as described in
// doc/disk.txt: the image is read into the memory when the disk is made, and
// written again, whole, whenever it is changed. It works on the sectors, as
// d64.c reads them, and changes only what it must: a file is written in free
// blocks, from the track next to the directory outwards, and the BAM and the
// directory are kept as a 1541 keeps them, so c1541, VICE and a 1541 read the
// disk; everything else on it, such as REL files and the errors of an image
// with them, stays as it is. Names are compared as PETSCII, at most 16
// characters, and every file is bytes, as on an embedded image (imgdrive.c).
// A file being written is in the memory until it is closed, and only then
// on the disk


#define DD_DIR_TRACK    18
#define DD_ENTRIES_MAX  144
#define DD_SECTORS_35   683
#define DD_SECTORS_40   768


typedef struct dd_open dd_open;


// The disk
typedef struct {
    drive           base;
    char*           path;       // Of the image
    unsigned char*  bytes;      // The image, or NULL if it could not be read
    size_t          size;
    unsigned        tracks;
    bool            read_only;
    dd_open*        writing;    // The files open for writing
} dd_drive;


// Where an entry of the directory is
typedef struct {
    unsigned        track;
    unsigned        sector;
    unsigned        slot;       // 0 to 7
} dd_place;


// A file open on the disk
struct dd_open {
    drive_file      base;
    bool            writing;
    // Reading: the block being read and the position in it
    unsigned        track;
    unsigned        sector;
    unsigned        pos;
    unsigned        end;        // The position after its last byte
    bool            last;       // It is the last block
    // Writing: the file in the memory, and the entry it is to take
    unsigned char   name[16];
    size_t          name_len;
    char            type;
    unsigned char*  data;
    size_t          size;
    size_t          cap;
    uint64_t        reserved;   // Blocks it may take
    bool            has_place;  // It takes the place of the file at 'place'
    dd_place        place;      // when it is replaced with "@" or appended to
    dd_open*        next;
};


// The sectors of 'track'
static unsigned dd_sectors(unsigned track)
{
    return track <= 17 ? 21 : track <= 24 ? 19 : track <= 30 ? 18 : 17;
}


// The sector 'sector' of 'track', or NULL if there is none
static unsigned char* dd_sector(const dd_drive* disk, unsigned track, unsigned sector)
{
    if (track < 1 || track > disk->tracks || sector >= dd_sectors(track)) {
        return NULL;
    }
    size_t index = sector;
    for (unsigned t = 1; t < track; ++t) {
        index += dd_sectors(t);
    }
    return disk->bytes + index * 256u;
}


static unsigned char* dd_bam(const dd_drive* disk)
{
    return dd_sector(disk, DD_DIR_TRACK, 0);
}


static unsigned char* dd_entry(const dd_drive* disk, dd_place place)
{
    return dd_sector(disk, place.track, place.sector) + place.slot * 32u;
}


//-----------------------------------------------------------------------------
//  The BAM
//-----------------------------------------------------------------------------

// Whether the block at 'track' and 'sector' is free; the BAM has tracks 1 to
// 35, the others are never used
static bool dd_is_free(const dd_drive* disk, unsigned track, unsigned sector)
{
    const unsigned char* entry = dd_bam(disk) + 4 * track;
    return track <= 35 && (entry[1 + sector / 8] >> (sector % 8) & 1u) != 0;
}


static void dd_set_free(dd_drive* disk, unsigned track, unsigned sector, bool free)
{
    if (track < 1 || track > 35 || sector >= dd_sectors(track)
        || dd_is_free(disk, track, sector) == free) {
        return;
    }
    unsigned char* entry = dd_bam(disk) + 4 * track;
    entry[1 + sector / 8] ^= (unsigned char)(1u << (sector % 8));
    entry[0] = (unsigned char)(free ? entry[0] + 1 : entry[0] - 1);
}


// The blocks free for files, outside the track of the directory
static uint64_t dd_free(const dd_drive* disk)
{
    uint64_t free = 0;
    for (unsigned track = 1; track <= 35; ++track) {
        if (track != DD_DIR_TRACK) {
            free += dd_bam(disk)[4 * track];
        }
    }
    return free;
}


// The blocks reserved by the files being written
static uint64_t dd_reserved(const dd_drive* disk)
{
    uint64_t reserved = 0;
    for (const dd_open* file = disk->writing; file; file = file->next) {
        reserved += file->reserved;
    }
    return reserved;
}


// Take a free block for a file: on the tracks next to the directory first;
// false if there is none
static bool dd_take(dd_drive* disk, unsigned* track, unsigned* sector)
{
    for (unsigned d = 1; d < 35; ++d) {
        unsigned tracks[2] = { DD_DIR_TRACK - d, DD_DIR_TRACK + d };
        for (int i = 0; i < 2; ++i) {
            unsigned t = tracks[i];
            if (t < 1 || t > 35) {
                continue;
            }
            for (unsigned s = 0; s < dd_sectors(t); ++s) {
                if (dd_is_free(disk, t, s)) {
                    dd_set_free(disk, t, s, false);
                    *track = t;
                    *sector = s;
                    return true;
                }
            }
        }
    }
    return false;
}


// Free the blocks of the chain from 'track' and 'sector'
static void dd_free_chain(dd_drive* disk, unsigned track, unsigned sector)
{
    for (unsigned count = 0; count < DD_SECTORS_40; ++count) {
        unsigned char* block = dd_sector(disk, track, sector);
        if (!block || dd_is_free(disk, track, sector)) {
            return;
        }
        dd_set_free(disk, track, sector, true);
        if (block[0] == 0) {
            return;
        }
        track = block[0];
        sector = block[1];
    }
}


//-----------------------------------------------------------------------------
//  The directory
//-----------------------------------------------------------------------------

// The next entry of the directory after 'place', used or not; a 'slot' of 8
// begins at the first. False at its end
static bool dd_next_place(const dd_drive* disk, dd_place* place)
{
    if (place->slot < 7) {
        ++place->slot;
        return true;
    }
    const unsigned char* block = place->slot == 8 ? NULL : dd_sector(disk, place->track, place->sector);
    unsigned track = block ? block[0] : dd_bam(disk)[0];
    unsigned sector = block ? block[1] : dd_bam(disk)[1];
    if (track == 0 || !dd_sector(disk, track, sector)) {
        return false;
    }
    place->track = track;
    place->sector = sector;
    place->slot = 0;
    return true;
}


// The first place, to begin dd_next_place() with
static dd_place dd_first_place(void)
{
    dd_place place = { 0, 0, 8 };
    return place;
}


// The entry of the file named 'name', 'len' characters of PETSCII, in
// '*place'; false if there is none
static bool dd_find(const dd_drive* disk, const unsigned char* name, size_t len, dd_place* place)
{
    dd_place at = dd_first_place();
    for (unsigned count = 0; count < DD_ENTRIES_MAX * 2 && dd_next_place(disk, &at); ++count) {
        const unsigned char* entry = dd_entry(disk, at);
        if (entry[2] == 0) {
            continue;
        }
        size_t n = 16;
        while (n > 0 && entry[5 + n - 1] == 0xA0u) {
            --n;
        }
        if (n == len && memcmp(entry + 5, name, len) == 0) {
            *place = at;
            return true;
        }
    }
    return false;
}


// The number of files in the directory
static size_t dd_count(const dd_drive* disk)
{
    size_t count = 0;
    dd_place at = dd_first_place();
    for (unsigned n = 0; n < DD_ENTRIES_MAX * 2 && dd_next_place(disk, &at); ++n) {
        count += dd_entry(disk, at)[2] != 0;
    }
    return count;
}


// An entry that is not used, in '*place': one in the directory, or in a new
// block of it on its track; false if there is no room
static bool dd_free_place(dd_drive* disk, dd_place* place)
{
    if (dd_count(disk) >= DD_ENTRIES_MAX) {
        return false;
    }
    dd_place at = dd_first_place();
    dd_place last = at;
    while (dd_next_place(disk, &at)) {
        if (dd_entry(disk, at)[2] == 0) {
            *place = at;
            return true;
        }
        last = at;
    }
    if (last.slot == 8) {
        return false;
    }
    for (unsigned s = 1; s < dd_sectors(DD_DIR_TRACK); ++s) {
        if (dd_is_free(disk, DD_DIR_TRACK, s)) {
            dd_set_free(disk, DD_DIR_TRACK, s, false);
            unsigned char* block = dd_sector(disk, DD_DIR_TRACK, s);
            memset(block, 0, 256);
            block[1] = 0xFF;
            unsigned char* before = dd_sector(disk, last.track, last.sector);
            before[0] = DD_DIR_TRACK;
            before[1] = (unsigned char)s;
            place->track = DD_DIR_TRACK;
            place->sector = s;
            place->slot = 0;
            return true;
        }
    }
    return false;
}


// The name of a file in the directory, in UTF-8; allocated
static char* dd_name_of(const unsigned char* entry)
{
    size_t len = 16;
    while (len > 0 && entry[5 + len - 1] == 0xA0u) {
        --len;
    }
    char* name = (char*)xmalloc(len * UTF8_MAX_UNITS + 1);
    size_t at = 0;
    for (size_t i = 0; i < len; ++i) {
        unsigned char code = entry[5 + i];
        at += utf8_encode(name + at, code == 0xA0u ? ' '
                                                    : petscii_unicode(petscii_upper_graphics, code));
    }
    name[at] = '\0';
    return name;
}


// The type of an entry, as 'P', 'S', 'U', 'L' or 'D'
static char dd_type_of(const unsigned char* entry)
{
    static const char types[] = "DSPUL";
    unsigned kind = entry[2] & 7u;
    return kind < 5 ? types[kind] : 'D';
}


// The code of a type in an entry
static unsigned char dd_type_code(char type)
{
    return (unsigned char)(type == 'P' ? 2 : type == 'U' ? 3 : type == 'L' ? 4 : type == 'D' ? 0 : 1);
}


//-----------------------------------------------------------------------------
//  The image
//-----------------------------------------------------------------------------

// Write the image to its file: to a new one, which then replaces it, so a
// failure leaves the old one whole
static int dd_save(dd_drive* disk)
{
    size_t len = strlen(disk->path);
    static const char ext[] = ".c64tmp";
    char* temp = (char*)xmalloc(len + sizeof(ext));
    memcpy(temp, disk->path, len);
    memcpy(temp + len, ext, sizeof(ext));
    FILE* fp = fopen(temp, "wb");
    bool ok = fp && fwrite(disk->bytes, 1, disk->size, fp) == disk->size;
    if (fp && fclose(fp) != 0) {
        ok = false;
    }
    if (ok) {
#ifdef _WIN32
        remove(disk->path);     // rename() does not replace on Windows
#endif
        ok = rename(temp, disk->path) == 0;
    }
    if (!ok) {
        remove(temp);
    }
    xfree(temp);
    return ok ? DOS_OK : DOS_WRITE_ERROR;
}


// Read the image of 'disk' from its file; false if it is not one
static bool dd_load(dd_drive* disk)
{
    FILE* fp = fopen(disk->path, "rb");
    if (!fp) {
        return false;
    }
    size_t cap = DD_SECTORS_40 * 257u + 1;
    unsigned char* bytes = (unsigned char*)xmalloc(cap);
    size_t size = fread(bytes, 1, cap, fp);
    bool failed = ferror(fp) != 0;
    fclose(fp);
    unsigned tracks = size == DD_SECTORS_35 * 256u || size == DD_SECTORS_35 * 257u ? 35
                    : size == DD_SECTORS_40 * 256u || size == DD_SECTORS_40 * 257u ? 40 : 0;
    // The directory and the files must be readable, as d64_read() checks
    drive_image image;
    const char* problem;
    if (failed || tracks == 0 || !d64_read(bytes, size, &image, &problem)) {
        xfree(bytes);
        return false;
    }
    d64_image_free(&image);
    disk->bytes = bytes;
    disk->size = size;
    disk->tracks = tracks;
    return true;
}


//-----------------------------------------------------------------------------
//  Files
//-----------------------------------------------------------------------------

// The name of 'spec' in PETSCII; false if it has a character that has none
static bool dd_name(const file_spec* spec, unsigned char out[16], size_t* len)
{
    return d64_petscii_name(spec->name, out, len);
}


// Whether a file being written takes the place of the entry at 'place'
static bool dd_place_written(const dd_drive* disk, dd_place place)
{
    for (const dd_open* file = disk->writing; file; file = file->next) {
        if (file->has_place && file->place.track == place.track
            && file->place.sector == place.sector && file->place.slot == place.slot) {
            return true;
        }
    }
    return false;
}


// Whether a file named 'name' is being written as a new file
static bool dd_name_written(const dd_drive* disk, const unsigned char* name, size_t len)
{
    for (const dd_open* file = disk->writing; file; file = file->next) {
        if (!file->has_place && file->name_len == len && memcmp(file->name, name, len) == 0) {
            return true;
        }
    }
    return false;
}


static dd_open* dd_new_open(dd_drive* disk, bool writing)
{
    dd_open* file = (dd_open*)xmalloc(sizeof(dd_open));
    memset(file, 0, sizeof(dd_open));
    file->base.disk = &disk->base;
    file->writing = writing;
    if (writing) {
        file->next = disk->writing;
        disk->writing = file;
    }
    return file;
}


// Begin reading the block at 'track' and 'sector'
static void dd_begin_block(dd_drive* disk, dd_open* file, unsigned track, unsigned sector)
{
    const unsigned char* block = dd_sector(disk, track, sector);
    file->track = track;
    file->sector = sector;
    file->pos = 2;
    file->last = !block || block[0] == 0;
    // The last block ends at the position in its second byte, but a 1541
    // reads it whole if that is before its data
    file->end = !block ? 2 : block[0] != 0 || block[1] < 2 ? 256 : (unsigned)block[1] + 1;
}


static int dd_open_file(drive* base, const file_spec* spec, char type, char mode, bool replace,
                        drive_file** out)
{
    dd_drive* disk = (dd_drive*)base;
    *out = NULL;
    if (!disk->bytes) {
        return DOS_NOT_READY;
    }
    if (disk->read_only && mode != 'R') {
        return DOS_WRITE_PROTECT;
    }
    unsigned char name[16];
    size_t len;
    if (!dd_name(spec, name, &len)) {
        return mode == 'R' ? DOS_NOT_FOUND : DOS_SYNTAX_NAME;
    }
    dd_place place;
    bool found = dd_find(disk, name, len, &place);
    const unsigned char* entry = found ? dd_entry(disk, place) : NULL;
    if (mode == 'W') {
        if (found && !replace) {
            return DOS_EXISTS;
        }
        if ((found && dd_place_written(disk, place)) || dd_name_written(disk, name, len)) {
            return found ? DOS_WRITE_FILE_OPEN : DOS_EXISTS;
        }
        dd_place free_place;
        if (!found && !dd_free_place(disk, &free_place)) {
            return DOS_DISK_FULL;
        }
        dd_open* file = dd_new_open(disk, true);
        memcpy(file->name, name, len);
        file->name_len = len;
        file->type = type ? type : 'S';
        file->has_place = found;
        file->place = place;
        file->base.type = file->type;
        *out = &file->base;
        return DOS_OK;
    }
    if (!found) {
        return DOS_NOT_FOUND;
    }
    char found_type = dd_type_of(entry);
    if (type && found_type != type) {
        return DOS_TYPE_MISMATCH;
    }
    if (!(entry[2] & 0x80u) || dd_place_written(disk, place)) {
        return DOS_WRITE_FILE_OPEN;
    }
    if (mode == 'A') {
        // The file is read into the memory, and written again when closed
        dd_open* file = dd_new_open(disk, true);
        memcpy(file->name, name, len);
        file->name_len = len;
        file->type = found_type;
        file->has_place = true;
        file->place = place;
        file->base.type = found_type;
        dd_open reader;
        memset(&reader, 0, sizeof(reader));
        dd_begin_block(disk, &reader, entry[3], entry[4]);
        for (unsigned count = 0; count < DD_SECTORS_40 * 254u; ++count) {
            if (reader.pos >= reader.end) {
                const unsigned char* block = dd_sector(disk, reader.track, reader.sector);
                if (reader.last || !block) {
                    break;
                }
                dd_begin_block(disk, &reader, block[0], block[1]);
                continue;
            }
            if (file->size == file->cap) {
                file->cap = file->cap < 1024 ? 1024 : alloc_mul(file->cap, 2);
                file->data = (unsigned char*)xrealloc(file->data, file->cap);
            }
            file->data[file->size++] = dd_sector(disk, reader.track, reader.sector)[reader.pos++];
        }
        uint64_t blocks = (uint64_t)(entry[30] | entry[31] << 8);
        file->reserved = blocks;
        *out = &file->base;
        return DOS_OK;
    }
    dd_open* file = dd_new_open(disk, false);
    file->base.type = found_type;
    if (found_type == 'D') {
        file->last = true;
        file->pos = file->end = 2;
    } else {
        dd_begin_block(disk, file, entry[3], entry[4]);
    }
    *out = &file->base;
    return DOS_OK;
}


static int32_t dd_read(drive_file* base)
{
    dd_open* file = (dd_open*)base;
    dd_drive* disk = (dd_drive*)file->base.disk;
    while (file->pos >= file->end) {
        const unsigned char* block = dd_sector(disk, file->track, file->sector);
        if (file->last || !block) {
            return DRIVE_END;
        }
        dd_begin_block(disk, file, block[0], block[1]);
    }
    const unsigned char* block = dd_sector(disk, file->track, file->sector);
    return block ? block[file->pos++] : DRIVE_END;
}


// The blocks 'size' bytes take, at least 1, as a 1541 writes a block for an
// empty file too
static uint64_t dd_blocks(size_t size)
{
    uint64_t blocks = size / 254u + (size % 254u != 0);
    return blocks ? blocks : 1;
}


static int dd_write(drive_file* base, uint32_t ch)
{
    dd_open* file = (dd_open*)base;
    dd_drive* disk = (dd_drive*)file->base.disk;
    if (ch > 255u) {
        return DOS_NOT_BYTE;
    }
    // Room is reserved as the file grows, so it is there when it is closed;
    // a file that is replaced or appended to keeps its blocks until then
    uint64_t need = dd_blocks(file->size + 1);
    uint64_t own = file->has_place && dd_entry(disk, file->place)[2] != 0
                 ? (uint64_t)(dd_entry(disk, file->place)[30] | dd_entry(disk, file->place)[31] << 8)
                 : 0;
    if (need > file->reserved) {
        uint64_t more = need - file->reserved;
        uint64_t reserved = dd_reserved(disk);
        uint64_t free = dd_free(disk);
        // An appended file's own blocks are freed when it is written again
        bool appending = own > 0 && file->reserved <= own;
        if (!appending && (reserved > free || free - reserved < more)) {
            return DOS_DISK_FULL;
        }
        if (appending && need > own && (reserved - own > free || free - (reserved - own) < need - own)) {
            return DOS_DISK_FULL;
        }
        file->reserved = need;
    }
    if (file->size == file->cap) {
        file->cap = file->cap < 1024 ? 1024 : alloc_mul(file->cap, 2);
        file->data = (unsigned char*)xrealloc(file->data, file->cap);
    }
    file->data[file->size++] = (unsigned char)ch;
    return DOS_OK;
}


// Write the file 'file' to free blocks of the disk; gives its first block
// and its blocks. False if there are not enough
static bool dd_write_chain(dd_drive* disk, const dd_open* file, unsigned* first_track,
                           unsigned* first_sector, uint64_t* blocks)
{
    *blocks = dd_blocks(file->size);
    if (dd_free(disk) < *blocks) {
        return false;
    }
    unsigned track = 0;
    unsigned sector = 0;
    unsigned char* before = NULL;
    size_t at = 0;
    for (uint64_t i = 0; i < *blocks; ++i) {
        unsigned t;
        unsigned s;
        dd_take(disk, &t, &s);
        unsigned char* block = dd_sector(disk, t, s);
        if (before) {
            before[0] = (unsigned char)t;
            before[1] = (unsigned char)s;
        } else {
            track = t;
            sector = s;
        }
        size_t len = file->size - at < 254 ? file->size - at : 254;
        memset(block, 0, 256);
        memcpy(block + 2, file->data + at, len);
        at += len;
        block[0] = 0;
        block[1] = (unsigned char)(len + 1);
        before = block;
    }
    *first_track = track;
    *first_sector = sector;
    return true;
}


// Write a file being written to the disk when it is closed
static int dd_finish(dd_drive* disk, dd_open* file)
{
    unsigned char* entry = NULL;
    unsigned old_track = 0;
    unsigned old_sector = 0;
    bool had_old = false;
    if (file->has_place && dd_entry(disk, file->place)[2] != 0) {
        entry = dd_entry(disk, file->place);
        old_track = entry[3];
        old_sector = entry[4];
        had_old = dd_type_of(entry) != 'D';
    }
    // The old blocks of the file are freed first, so an appended file fits
    // where it was; they are written again before anything else is
    if (had_old) {
        dd_free_chain(disk, old_track, old_sector);
    }
    unsigned track;
    unsigned sector;
    uint64_t blocks;
    if (!dd_write_chain(disk, file, &track, &sector, &blocks)) {
        return DOS_DISK_FULL;
    }
    if (!entry) {
        dd_place place;
        if (!dd_free_place(disk, &place)) {
            dd_free_chain(disk, track, sector);
            return DOS_DISK_FULL;
        }
        entry = dd_entry(disk, place);
        memset(entry + 2, 0, 30);
    }
    entry[2] = (unsigned char)(0x80u | dd_type_code(file->type));
    entry[3] = (unsigned char)track;
    entry[4] = (unsigned char)sector;
    memset(entry + 5, 0xA0, 16);
    memcpy(entry + 5, file->name, file->name_len);
    memset(entry + 21, 0, 9);
    entry[30] = (unsigned char)(blocks & 255u);
    entry[31] = (unsigned char)(blocks >> 8);
    return dd_save(disk);
}


static int dd_close(drive_file* base)
{
    dd_open* file = (dd_open*)base;
    dd_drive* disk = (dd_drive*)file->base.disk;
    int code = DOS_OK;
    if (file->writing) {
        for (dd_open** link = &disk->writing; *link; link = &(*link)->next) {
            if (*link == file) {
                *link = file->next;
                break;
            }
        }
        code = dd_finish(disk, file);
        xfree(file->data);
    }
    xfree(file);
    return code;
}


static int dd_scratch(drive* base, const file_spec* spec, size_t* count)
{
    dd_drive* disk = (dd_drive*)base;
    *count = 0;
    if (!disk->bytes) {
        return DOS_NOT_READY;
    }
    if (disk->read_only) {
        return DOS_WRITE_PROTECT;
    }
    unsigned char name[16];
    size_t len;
    dd_place place;
    if (!dd_name(spec, name, &len) || !dd_find(disk, name, len, &place)) {
        return DOS_OK;
    }
    unsigned char* entry = dd_entry(disk, place);
    if ((spec->type && dd_type_of(entry) != spec->type) || (entry[2] & 0x40u)
        || dd_place_written(disk, place)) {
        return DOS_OK;
    }
    if (dd_type_of(entry) != 'D') {
        dd_free_chain(disk, entry[3], entry[4]);
    }
    entry[2] = 0;
    *count = 1;
    return dd_save(disk);
}


static int dd_rename(drive* base, const file_spec* new_name, const file_spec* old)
{
    dd_drive* disk = (dd_drive*)base;
    if (!disk->bytes) {
        return DOS_NOT_READY;
    }
    if (disk->read_only) {
        return DOS_WRITE_PROTECT;
    }
    unsigned char from[16];
    size_t from_len;
    dd_place place;
    if (!dd_name(old, from, &from_len) || !dd_find(disk, from, from_len, &place)) {
        return DOS_NOT_FOUND;
    }
    unsigned char to[16];
    size_t to_len;
    if (!dd_name(new_name, to, &to_len)) {
        return DOS_SYNTAX_NAME;
    }
    dd_place there;
    if (dd_find(disk, to, to_len, &there) || dd_name_written(disk, to, to_len)) {
        return DOS_EXISTS;
    }
    if (dd_place_written(disk, place)) {
        return DOS_WRITE_FILE_OPEN;
    }
    unsigned char* entry = dd_entry(disk, place);
    memset(entry + 5, 0xA0, 16);
    memcpy(entry + 5, to, to_len);
    return dd_save(disk);
}


static int dd_directory(drive* base, drive_directory* dir)
{
    dd_drive* disk = (dd_drive*)base;
    dir->name = NULL;
    dir->id = NULL;
    dir->entries = NULL;
    dir->count = 0;
    dir->free = 0;
    if (!disk->bytes) {
        return DOS_NOT_READY;
    }
    size_t cap = DD_ENTRIES_MAX * 2 + 16;
    dir->entries = (drive_entry*)xmalloc(alloc_mul(cap, sizeof(drive_entry)));
    dd_place at = dd_first_place();
    for (unsigned n = 0; n < DD_ENTRIES_MAX * 2 && dd_next_place(disk, &at); ++n) {
        const unsigned char* entry = dd_entry(disk, at);
        if (entry[2] == 0) {
            continue;
        }
        drive_entry* out = &dir->entries[dir->count++];
        out->name = dd_name_of(entry);
        out->type = dd_type_of(entry);
        out->blocks = (uint64_t)(entry[30] | entry[31] << 8);
        out->locked = (entry[2] & 0x40u) != 0;
        out->open = !(entry[2] & 0x80u) || dd_place_written(disk, at);
    }
    // New files being written are splat files at the end, as on a 1541
    for (const dd_open* file = disk->writing; file && dir->count < cap; file = file->next) {
        if (file->has_place) {
            continue;
        }
        unsigned char entry[32];
        memset(entry, 0xA0, sizeof(entry));
        memcpy(entry + 5, file->name, file->name_len);
        drive_entry* out = &dir->entries[dir->count++];
        out->name = dd_name_of(entry);
        out->type = file->type;
        out->blocks = 0;
        out->locked = false;
        out->open = true;
    }
    const unsigned char* bam = dd_bam(disk);
    unsigned char header[32];
    memset(header, 0xA0, sizeof(header));
    memcpy(header + 5, bam + 0x90, 16);
    dir->name = dd_name_of(header);
    char id[5 * UTF8_MAX_UNITS + 1];
    size_t len = 0;
    for (int i = 0; i < 5; ++i) {
        unsigned char code = bam[0xA2 + i];
        len += utf8_encode(id + len, code == 0xA0u ? ' ' : petscii_unicode(petscii_upper_graphics, code));
    }
    id[len] = '\0';
    char* copy = (char*)xmalloc(len + 1);
    memcpy(copy, id, len + 1);
    dir->id = copy;
    uint64_t free = dd_free(disk);
    uint64_t reserved = dd_reserved(disk);
    dir->free = free > reserved ? free - reserved : 0;
    return DOS_OK;
}


static const drive_ops dd_ops = {
    dd_open_file, dd_read, dd_write, dd_close, dd_scratch, dd_rename, dd_directory
};


RT_STATIC drive* d64_drive_new(const char* path, bool read_only)
{
    dd_drive* disk = (dd_drive*)xmalloc(sizeof(dd_drive));
    disk->base.ops = &dd_ops;
    size_t len = strlen(path);
    disk->path = (char*)xmalloc(len + 1);
    memcpy(disk->path, path, len + 1);
    disk->bytes = NULL;
    disk->size = 0;
    disk->tracks = 0;
    disk->read_only = read_only;
    disk->writing = NULL;
    dd_load(disk);
    return &disk->base;
}


RT_STATIC void d64_drive_free(drive* base)
{
    dd_drive* disk = (dd_drive*)base;
    xfree(disk->bytes);
    xfree(disk->path);
    xfree(disk);
}
