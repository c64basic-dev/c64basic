#include <runtime/alloc.h>
#include <runtime/drive.h>
#include <runtime/petscii.h>
#include <runtime/types.h>
#include <runtime/utf8.h>
#include <runtime/util.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>


// Images of 1541 disks, .d64 files, as described in doc/disk.txt: 35 or 40
// tracks of 256-byte sectors, 21 on the outer tracks down to 17 on the inner
// ones, perhaps with a byte of errors for each sector after them. Track 18
// holds the BAM, with the name and ID of the disk, at sector 0, and the
// directory, a chain of sectors of 8 entries of 32 bytes, from sector 1. A
// file is a chain of sectors, each with the track and sector of the next in
// its first two bytes, and 254 bytes of data; the last has track 0, and the
// position of its last byte instead of the sector, which a 1541 reads whole
// if that position is 0 or 1, as a disk that was full when written can have


#define D64_SECTORS_35  683     // Sectors of an image of 35 tracks
#define D64_SECTORS_40  768     // and of 40
#define D64_DIR_TRACK   18
#define D64_ENTRIES_MAX 144     // A 1541 has room for so many files


// An image being read
typedef struct {
    const unsigned char*    bytes;
    unsigned                tracks;
} d64_disk;


// The sectors of 'track'
static unsigned d64_sectors(unsigned track)
{
    return track <= 17 ? 21 : track <= 24 ? 19 : track <= 30 ? 18 : 17;
}


// The sector 'sector' of 'track', or NULL if there is none
static const unsigned char* d64_sector(const d64_disk* disk, unsigned track, unsigned sector)
{
    if (track < 1 || track > disk->tracks || sector >= d64_sectors(track)) {
        return NULL;
    }
    size_t index = sector;
    for (unsigned t = 1; t < track; ++t) {
        index += d64_sectors(t);
    }
    return disk->bytes + index * 256u;
}


// The PETSCII of 'len' bytes at 'text', without the shifted spaces ($A0)
// that pad it, and others as spaces, as a 1541 shows them, as Unicode in
// UTF-8; allocated
static char* d64_text(const unsigned char* text, size_t len)
{
    while (len > 0 && text[len - 1] == 0xA0u) {
        --len;
    }
    char* str = (char*)xmalloc(len * UTF8_MAX_UNITS + 1);
    size_t at = 0;
    for (size_t i = 0; i < len; ++i) {
        codepoint code = text[i] == 0xA0u ? ' ' : petscii_unicode(petscii_upper_graphics, text[i]);
        at += utf8_encode(str + at, code);
    }
    str[at] = '\0';
    return str;
}


// The data of the file whose first sector is at 'track' and 'sector', in
// '*data' and '*size'; false if its chain is broken
static bool d64_file_data(const d64_disk* disk, unsigned track, unsigned sector,
                          unsigned char** data, size_t* size)
{
    size_t cap = 0;
    *data = NULL;
    *size = 0;
    for (unsigned count = 0; ; ++count) {
        const unsigned char* block = d64_sector(disk, track, sector);
        if (!block || count >= D64_SECTORS_40) {
            xfree(*data);
            *data = NULL;
            return false;
        }
        // The last block ends at the position in its second byte, but a
        // 1541 reads it whole if that is before its data, as VICE does
        size_t len = block[0] == 0 && block[1] >= 2 ? (size_t)block[1] - 1 : 254;
        if (*size + len > cap) {
            cap = cap < 1024 ? 1024 : cap * 2;
            *data = (unsigned char*)xrealloc(*data, cap);
        }
        memcpy(*data + *size, block + 2, len);
        *size += len;
        if (block[0] == 0) {
            return true;
        }
        track = block[0];
        sector = block[1];
    }
}


RT_STATIC void d64_image_free(drive_image* image)
{
    drive_image_file* files = (drive_image_file*)image->files;
    for (size_t i = 0; i < image->count; ++i) {
        xfree((char*)files[i].name);
        xfree((unsigned char*)files[i].data);
    }
    xfree(files);
    xfree((char*)image->name);
    xfree((char*)image->id);
    image->name = NULL;
    image->id = NULL;
    image->files = NULL;
    image->count = 0;
    image->free = 0;
}


RT_STATIC bool d64_read(const unsigned char* bytes, size_t size, drive_image* image,
                        const char** problem)
{
    image->name = NULL;
    image->id = NULL;
    image->files = NULL;
    image->count = 0;
    image->free = 0;
    d64_disk disk;
    disk.bytes = bytes;
    if (size == D64_SECTORS_35 * 256u || size == D64_SECTORS_35 * 257u) {
        disk.tracks = 35;
    } else if (size == D64_SECTORS_40 * 256u || size == D64_SECTORS_40 * 257u) {
        disk.tracks = 40;
    } else {
        *problem = "a .d64 image is 174848 bytes, or 175531 with errors";
        return false;
    }
    const unsigned char* bam = d64_sector(&disk, D64_DIR_TRACK, 0);
    image->name = d64_text(bam + 0x90, 16);
    image->id = d64_text(bam + 0xA2, 5);
    unsigned free = 0;
    for (unsigned track = 1; track <= 35; ++track) {
        if (track != D64_DIR_TRACK) {
            free += bam[4 * track];
        }
    }
    image->free = (uint16_t)free;

    drive_image_file* files = NULL;
    size_t cap = 0;
    unsigned track = bam[0];
    unsigned sector = bam[1];
    size_t used = 0;
    for (unsigned count = 0; track != 0; ++count) {
        const unsigned char* block = d64_sector(&disk, track, sector);
        if (!block || count >= d64_sectors(D64_DIR_TRACK)) {
            image->files = files;
            d64_image_free(image);
            *problem = "its directory is broken";
            return false;
        }
        for (unsigned slot = 0; slot < 8; ++slot) {
            const unsigned char* entry = block + slot * 32u;
            unsigned kind = entry[2];
            if (kind != 0 && used == D64_ENTRIES_MAX) {
                continue;
            }
            if (image->count == cap) {
                cap = cap < 16 ? 16 : cap * 2;
                files = (drive_image_file*)xrealloc(files, alloc_mul(cap, sizeof(drive_image_file)));
            }
            drive_image_file* file = &files[image->count++];
            if (kind == 0) {
                // A file scratched, or an entry never used: a place a new
                // file takes, as on a 1541
                file->name = d64_text(entry, 0);
                file->type = '\0';
                file->locked = false;
                file->closed = true;
                file->blocks = 0;
                file->data = NULL;
                file->size = 0;
                continue;
            }
            ++used;
            file->name = d64_text(entry + 5, 16);
            static const char types[] = "DSPUL";
            file->type = (kind & 7u) < 5 ? types[kind & 7u] : 'D';
            file->locked = (kind & 0x40u) != 0;
            file->closed = (kind & 0x80u) != 0;
            file->blocks = (uint16_t)(entry[30] | entry[31] << 8);
            unsigned char* data = NULL;
            file->data = NULL;
            file->size = 0;
            if (file->type != 'D' && !d64_file_data(&disk, entry[3], entry[4], &data, &file->size)) {
                // A splat file may well be broken, as it was never closed
                if (file->closed) {
                    image->files = files;
                    d64_image_free(image);
                    *problem = "the chain of sectors of a file is broken";
                    return false;
                }
            }
            file->data = data;
        }
        track = block[0];
        sector = block[1];
    }
    // The places after the last file are not kept: a new file comes last
    while (image->count > 0 && files[image->count - 1].type == '\0') {
        xfree((char*)files[--image->count].name);
    }
    image->files = files;
    return true;
}


RT_STATIC bool d64_petscii_name(char_range name, unsigned char out[16], size_t* len)
{
    *len = 0;
    while (name.len > 0 && *len < 16) {
        codepoint ch;
        size_t used = utf8_decode_lenient(&ch, name.str, name.len);
        int code = petscii_of(ch);
        if (code < 0) {
            return false;
        }
        out[(*len)++] = (unsigned char)code;
        name.str += used;
        name.len -= used;
    }
    return true;
}
