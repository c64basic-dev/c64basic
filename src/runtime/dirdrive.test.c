#include <runtime/alloc.h>
#include <runtime/chars.h>
#include <runtime/drive.h>
#include <runtime/filespec.h>
#include <runtime/fsys.h>
#include <runtime/init.h>
#include <testing.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "test_runtime.h"

#ifdef _WIN32
    #include <direct.h>
    #define make_dir(path) _mkdir(path)
    #define remove_dir(path) _rmdir(path)
#else
    #include <sys/stat.h>
    #include <unistd.h>
    #define make_dir(path) mkdir(path, 0777)
    #define remove_dir(path) rmdir(path)
#endif


// The directory of the test driver, where the files of the tests are made,
// so they end up in out/; with a separator at its end, or empty
static char test_dir[1024];


// The path of 'name' in it
static const char* in_dir(const char* name)
{
    static char path[1200];
    snprintf(path, sizeof(path), "%s%s", test_dir, name);
    return path;
}


// Make the file 'name' holding 'len' bytes of 'bytes'
static void make_file(const char* name, const char* bytes, size_t len)
{
    FILE* fp = fopen(in_dir(name), "wb");
    TEST(fp != NULL);
    fwrite(bytes, 1, len, fp);
    fclose(fp);
}


// Whether the file 'name' holds exactly 'len' bytes of 'bytes'
static bool file_holds(const char* name, const char* bytes, size_t len)
{
    FILE* fp = fopen(in_dir(name), "rb");
    if (!fp) {
        return false;
    }
    char got[256];
    size_t n = fread(got, 1, sizeof(got), fp);
    fclose(fp);
    return n == len && memcmp(got, bytes, len) == 0;
}


// Whether there is a file 'name'
static bool exists(const char* name)
{
    FILE* fp = fopen(in_dir(name), "rb");
    if (fp) {
        fclose(fp);
    }
    return fp != NULL;
}


// Open 'name', parsed as a name on disk, on 'disk'
static int open_file(drive* disk, const char* name, char mode, drive_file** file)
{
    file_spec spec;
    TEST(fspec_parse_disk(&spec, range_z(name)) == fspec_ok);
    return disk->ops->open(disk, &spec, spec.type, mode, spec.replace, file);
}


// Write the 'count' characters of 'chars' to a new file 'name' on 'disk'
static int write_file(drive* disk, const char* name, const uint32_t* chars, size_t count)
{
    drive_file* file;
    int code = open_file(disk, name, 'W', &file);
    if (code != DOS_OK) {
        return code;
    }
    for (size_t i = 0; i < count; ++i) {
        code = disk->ops->write(file, chars[i]);
        if (code != DOS_OK) {
            disk->ops->close(file);
            return code;
        }
    }
    return disk->ops->close(file);
}


// Whether the file 'name' on 'disk' reads as the 'count' characters of
// 'chars', and then ends
static bool reads_as(drive* disk, const char* name, const int32_t* chars, size_t count)
{
    drive_file* file;
    if (open_file(disk, name, 'R', &file) != DOS_OK) {
        return false;
    }
    bool same = true;
    for (size_t i = 0; i < count && same; ++i) {
        same = disk->ops->read(file) == chars[i];
    }
    same = same && disk->ops->read(file) == DRIVE_END;
    disk->ops->close(file);
    return same;
}


// A file of a CBM name is bytes, with its type as its extension; it is not
// written again without "@", which replaces it
static void test_bytes(drive* disk)
{
    static const uint32_t chars[] = { 65, 200, 13 };
    static const int32_t back[] = { 65, 200, 13 };
    TEST(write_file(disk, "DRVSCORES,S,W", chars, 3) == DOS_OK);
    TEST(file_holds("DRVSCORES.SEQ", "A\xC8\r", 3));
    TEST(reads_as(disk, "DRVSCORES", back, 3));
    TEST(reads_as(disk, "DRVSCORES,S", back, 3));
    TEST(write_file(disk, "DRVSCORES,S,W", chars, 1) == DOS_EXISTS);
    TEST(write_file(disk, "@0:DRVSCORES,S,W", chars, 1) == DOS_OK);
    TEST(file_holds("DRVSCORES.SEQ", "A", 1));
    TEST(!exists("DRVSCORES.SEQ.c64tmp"));
    drive_file* file;
    TEST(open_file(disk, "DRVSCORES,P,R", 'R', &file) == DOS_TYPE_MISMATCH);
    TEST(open_file(disk, "DRVNOPE,S,R", 'R', &file) == DOS_NOT_FOUND);
    static const uint32_t pi[] = { 960 };
    TEST(write_file(disk, "@0:DRVSCORES,S,W", pi, 1) == DOS_NOT_BYTE);
    remove(in_dir("DRVSCORES.SEQ"));
}


// A native path is text in UTF-8, a new line being CHR$(13); what is not
// valid UTF-8 is read as U+FFFD, but read as bytes with ",U"
static void test_text(drive* disk)
{
    static const uint32_t chars[] = { 'a', 0xE6, 13 };
    static const int32_t back[] = { 'a', 0xE6, 13 };
    remove(in_dir("drv_text.txt"));     // Left by a run that was stopped
    TEST(write_file(disk, "drv_text.txt", chars, 3) == DOS_OK);
    TEST(file_holds("drv_text.txt", "a\xC3\xA6\n", 4));
    TEST(reads_as(disk, "drv_text.txt", back, 3));
    make_file("drv_raw.txt", "x\xFF\r\ny", 5);
    static const int32_t raw[] = { 'x', 0xFFFD, 13, 'y' };
    TEST(reads_as(disk, "drv_raw.txt", raw, 4));
    static const int32_t bytes[] = { 'x', 0xFF, '\r', '\n', 'y' };
    TEST(reads_as(disk, "drv_raw.txt,u", bytes, 5));
    // Bad sequences one after the other: a U+FFFD for each first byte with
    // the continuation bytes after it, and what follows is read again
    make_file("drv_bad.txt", "\xF0\xC2\xC2\x41\x80\x80\x80Z\xC3", 9);
    static const int32_t bad[] = { 0xFFFD, 0xFFFD, 0xFFFD, 'A', 0xFFFD, 'Z', 0xFFFD };
    TEST(reads_as(disk, "drv_bad.txt", bad, 7));
    remove(in_dir("drv_bad.txt"));
    remove(in_dir("drv_text.txt"));
    remove(in_dir("drv_raw.txt"));
}


// A CBM name is looked up as written, then in lower case; names that cannot
// be files everywhere are "33,SYNTAX ERROR"
static void test_names(drive* disk)
{
    make_file("drvlow.seq", "z", 1);
    static const int32_t z[] = { 'z' };
    TEST(reads_as(disk, "DRVLOW", z, 1));
    remove(in_dir("drvlow.seq"));
    drive_file* file;
    TEST(open_file(disk, "CON", 'R', &file) == DOS_SYNTAX_NAME);
    TEST(open_file(disk, "COM1.SEQ", 'R', &file) == DOS_SYNTAX_NAME);
    TEST(open_file(disk, "A*B", 'R', &file) == DOS_SYNTAX_NAME);
    TEST(open_file(disk, "DRVX.", 'R', &file) == DOS_SYNTAX_NAME);
    TEST(open_file(disk, "DRV<X", 'R', &file) == DOS_SYNTAX_NAME);
}


// S removes plain files directly in the directory, never a directory; R
// keeps the type and never replaces a file; a file open for writing cannot
// be opened again
static void test_commands(drive* disk)
{
    static const uint32_t chars[] = { 'Q' };
    TEST(write_file(disk, "DRVA,S,W", chars, 1) == DOS_OK);
    TEST(write_file(disk, "DRVB,P,W", chars, 1) == DOS_OK);
    file_spec old_spec;
    file_spec new_spec;
    TEST(fspec_parse_disk(&old_spec, range_z("DRVA")) == fspec_ok);
    TEST(fspec_parse_disk(&new_spec, range_z("DRVC")) == fspec_ok);
    TEST(disk->ops->rename(disk, &new_spec, &old_spec) == DOS_OK);
    TEST(exists("DRVC.SEQ") && !exists("DRVA.SEQ"));
    TEST(fspec_parse_disk(&new_spec, range_z("DRVB")) == fspec_ok);
    TEST(fspec_parse_disk(&old_spec, range_z("DRVC")) == fspec_ok);
    TEST(disk->ops->rename(disk, &new_spec, &old_spec) == DOS_EXISTS);
    TEST(fspec_parse_disk(&old_spec, range_z("DRVNOPE")) == fspec_ok);
    TEST(disk->ops->rename(disk, &new_spec, &old_spec) == DOS_NOT_FOUND);

    size_t count = 9;
    TEST(fspec_parse_disk(&old_spec, range_z("DRVC")) == fspec_ok);
    TEST(disk->ops->scratch(disk, &old_spec, &count) == DOS_OK && count == 1);
    TEST(!exists("DRVC.SEQ"));
    TEST(disk->ops->scratch(disk, &old_spec, &count) == DOS_OK && count == 0);
    TEST(fspec_parse_disk(&old_spec, range_z("sub/drv.txt")) == fspec_ok);
    TEST(disk->ops->scratch(disk, &old_spec, &count) == DOS_SYNTAX_NAME);
    make_dir(in_dir("DRVDIR.SEQ"));
    TEST(fspec_parse_disk(&old_spec, range_z("DRVDIR")) == fspec_ok);
    TEST(disk->ops->scratch(disk, &old_spec, &count) == DOS_OK && count == 0);
    TEST(write_file(disk, "@0:DRVDIR,S,W", chars, 1) == DOS_EXISTS);
    remove_dir(in_dir("DRVDIR.SEQ"));

    drive_file* writing;
    drive_file* reading;
    TEST(open_file(disk, "DRVB,P,A", 'A', &writing) == DOS_OK);
    TEST(open_file(disk, "DRVB", 'R', &reading) == DOS_WRITE_FILE_OPEN);
    TEST(disk->ops->write(writing, 'R') == DOS_OK);
    TEST(disk->ops->close(writing) == DOS_OK);
    TEST(file_holds("DRVB.PRG", "QR", 2));
    remove(in_dir("DRVB.PRG"));
}


// Whether 'entry' is 'name' of 'type', with 'blocks', and being written
// if 'open'
static bool entry_is(const drive_entry* entry, const char* name, char type, uint64_t blocks,
                     bool open)
{
    return strcmp(entry->name, name) == 0 && entry->type == type && entry->blocks == blocks
        && entry->open == open;
}


// The files of test_directory()
static const char* const list_files[] = {
    "SCORES.SEQ", "game.prg", "data.csv", "README", "Mixed.prg", ".hidden",
    "OLD.SEQ.c64tmp", "NEW.SEQ"
};


// Remove the files and directories of test_directory(), also those left by
// a run that was stopped
static void remove_list(void)
{
    char path[64];
    for (size_t i = 0; i < sizeof(list_files) / sizeof(list_files[0]); ++i) {
        snprintf(path, sizeof(path), "drv_list/%s", list_files[i]);
        remove(in_dir(path));
    }
    remove_dir(in_dir("drv_list/sub"));
    remove_dir(in_dir("drv_list"));
}


// The directory has the plain files, sorted by the names they are opened
// by: the CBM name of a file with the extension of a type, otherwise the
// native name; not hidden files, directories or the new files of "@"
static void test_directory(void)
{
    remove_list();
    make_dir(in_dir("drv_list"));
    make_dir(in_dir("drv_list/sub"));
    char block[300];
    memset(block, 'x', sizeof(block));
    make_file("drv_list/SCORES.SEQ", block, 300);
    make_file("drv_list/game.prg", "x", 1);
    make_file("drv_list/data.csv", "", 0);
    make_file("drv_list/README", block, 254);
    make_file("drv_list/Mixed.prg", block, 255);
    make_file("drv_list/.hidden", "x", 1);
    make_file("drv_list/OLD.SEQ.c64tmp", "x", 1);
    drive* disk = dir_drive_new(in_dir("drv_list"), false);
    drive_file* writing;
    TEST(open_file(disk, "NEW,S,W", 'W', &writing) == DOS_OK);
    drive_directory dir;
    TEST(disk->ops->directory(disk, &dir) == DOS_OK);
    TEST(strcmp(dir.name, "drv_list") == 0);
    TEST(dir.count == 6);
    if (dir.count == 6) {
        TEST(entry_is(&dir.entries[0], "./README", 'S', 1, false));
        TEST(entry_is(&dir.entries[1], "GAME", 'P', 1, false));
        TEST(entry_is(&dir.entries[2], "Mixed.prg", 'P', 2, false));
        TEST(entry_is(&dir.entries[3], "NEW", 'S', 0, true));
        TEST(entry_is(&dir.entries[4], "SCORES", 'S', 2, false));
        TEST(entry_is(&dir.entries[5], "data.csv", 'S', 0, false));
    }
    drive_directory_free(&dir);
    TEST(dir.count == 0 && dir.entries == NULL && dir.name == NULL);
    TEST(disk->ops->close(writing) == DOS_OK);
    dir_drive_free(disk);
    TEST(exists("drv_list/NEW.SEQ"));
    remove_list();
    TEST(!exists("drv_list/NEW.SEQ"));
}


// An embedded disk works as a directory with its files does, in the memory:
// read-only, every change is "26,WRITE PROTECT ON"; read-write, a file is
// copied when it is changed, and the files it was made from stay as they
// are
static void test_embedded(void)
{
    static const unsigned char scores[] = { 'A', ',', '1', 13 };
    static const unsigned char notes[] = { 'h', 0xC3, 0xA6, '\n' };
    static const drive_static_file files[] = {
        { "SCORES.SEQ", scores, sizeof(scores) },
        { "notes.txt", notes, sizeof(notes) },
        { "EMPTY", NULL, 0 },
    };
    static const int32_t scores_back[] = { 'A', ',', '1', 13 };
    static const int32_t notes_back[] = { 'h', 0xE6, 13 };
    static const uint32_t chars[] = { 'Q', 13 };

    drive* disk = mem_drive_new("EMBEDDED", files, 3, true);
    TEST(reads_as(disk, "SCORES", scores_back, 4));
    TEST(reads_as(disk, "notes.txt", notes_back, 3));
    TEST(reads_as(disk, "./EMPTY", NULL, 0));
    TEST(write_file(disk, "NEW,S,W", chars, 2) == DOS_WRITE_PROTECT);
    file_spec spec;
    size_t count = 9;
    TEST(fspec_parse_disk(&spec, range_z("SCORES")) == fspec_ok);
    TEST(disk->ops->scratch(disk, &spec, &count) == DOS_WRITE_PROTECT);
    drive_directory dir;
    TEST(disk->ops->directory(disk, &dir) == DOS_OK);
    TEST(strcmp(dir.name, "EMBEDDED") == 0 && dir.count == 3);
    if (dir.count == 3) {
        TEST(entry_is(&dir.entries[0], "./EMPTY", 'S', 0, false));
        TEST(entry_is(&dir.entries[1], "SCORES", 'S', 1, false));
        TEST(entry_is(&dir.entries[2], "notes.txt", 'S', 1, false));
    }
    drive_directory_free(&dir);
    dir_drive_free(disk);

    disk = mem_drive_new("EMBEDDED", files, 3, false);
    TEST(write_file(disk, "@0:SCORES,S,W", chars, 2) == DOS_OK);
    static const int32_t q[] = { 'Q', 13 };
    TEST(reads_as(disk, "SCORES", q, 2));
    TEST(scores[0] == 'A');
    drive_file* file;
    TEST(open_file(disk, "notes.txt,a", 'A', &file) == DOS_OK);
    TEST(disk->ops->write(file, 'x') == DOS_OK);
    TEST(disk->ops->close(file) == DOS_OK);
    static const int32_t more[] = { 'h', 0xE6, 13, 'x' };
    TEST(reads_as(disk, "notes.txt", more, 4));
    TEST(notes[3] == '\n');
    TEST(write_file(disk, "sub/x.txt", chars, 1) == DOS_WRITE_ERROR);
    TEST(fspec_parse_disk(&spec, range_z("SCORES")) == fspec_ok);
    TEST(disk->ops->scratch(disk, &spec, &count) == DOS_OK && count == 1);
    TEST(open_file(disk, "SCORES", 'R', &file) == DOS_NOT_FOUND);
    dir_drive_free(disk);
}


// A read-only native directory refuses every change with "26,WRITE PROTECT
// ON", but is read as any other
static void test_read_only(void)
{
    make_file("DRVRO.SEQ", "R", 1);
    drive* disk = dir_drive_new(test_dir, true);
    static const int32_t r[] = { 'R' };
    TEST(reads_as(disk, "DRVRO", r, 1));
    static const uint32_t chars[] = { 'Q' };
    TEST(write_file(disk, "@0:DRVRO,S,W", chars, 1) == DOS_WRITE_PROTECT);
    drive_file* file;
    TEST(open_file(disk, "DRVRO,S,A", 'A', &file) == DOS_WRITE_PROTECT);
    file_spec spec;
    size_t count = 9;
    TEST(fspec_parse_disk(&spec, range_z("DRVRO")) == fspec_ok);
    TEST(disk->ops->scratch(disk, &spec, &count) == DOS_WRITE_PROTECT);
    TEST(file_holds("DRVRO.SEQ", "R", 1));
    dir_drive_free(disk);
    remove(in_dir("DRVRO.SEQ"));
}


// A .d64 image is read with its name, ID and blocks free from the BAM, and
// its files from the directory, a file of several blocks whole; an image
// that is not one is refused
static void test_d64(void)
{
    static unsigned char bytes[683 * 256];
    memset(bytes, 0, sizeof(bytes));
    unsigned char* bam = bytes + 357 * 256;     // Track 18, sector 0
    bam[0] = 18;
    bam[1] = 1;
    memset(bam + 0x90, 0xA0, 27);
    memcpy(bam + 0x90, "UNIT", 4);
    memcpy(bam + 0xA2, "XY", 2);
    memcpy(bam + 0xA5, "2A", 2);
    bam[4] = 5;                                 // Free on track 1
    unsigned char* dir = bytes + 358 * 256;     // Track 18, sector 1
    dir[1] = 0xFF;
    dir[2] = 0x82;
    dir[3] = 1;
    dir[4] = 0;
    memset(dir + 5, 0xA0, 16);
    memcpy(dir + 5, "ONE", 3);
    dir[30] = 2;
    bytes[0] = 1;                               // Track 1, sector 0, then 1
    bytes[1] = 1;
    memset(bytes + 2, 'a', 254);
    bytes[256] = 0;
    bytes[257] = 4;
    memset(bytes + 258, 'b', 3);

    drive_image image;
    const char* problem = NULL;
    TEST(d64_read(bytes, sizeof(bytes), &image, &problem));
    TEST(strcmp(image.name, "UNIT") == 0 && strcmp(image.id, "XY 2A") == 0);
    TEST(image.free == 5 && image.count == 1);
    if (image.count == 1) {
        const drive_image_file* file = &image.files[0];
        TEST(strcmp(file->name, "ONE") == 0 && file->type == 'P' && file->closed);
        TEST(file->blocks == 2 && file->size == 257);
        TEST(file->data[253] == 'a' && file->data[254] == 'b' && file->data[256] == 'b');
    }

    // Read-write, the blocks are counted, so a disk can be full
    drive* disk = image_drive_new(&image, false);
    static const int32_t back[] = { 'a' };
    drive_file* file;
    TEST(open_file(disk, "ONE", 'R', &file) == DOS_OK);
    TEST(disk->ops->read(file) == back[0]);
    TEST(disk->ops->close(file) == DOS_OK);
    TEST(open_file(disk, "one", 'R', &file) == DOS_NOT_FOUND);
    TEST(open_file(disk, "BIG,S,W", 'W', &file) == DOS_OK);
    int code = DOS_OK;
    for (int i = 0; i < 6 * 254 && code == DOS_OK; ++i) {
        code = disk->ops->write(file, 'x');
    }
    TEST(code == DOS_DISK_FULL);
    TEST(disk->ops->close(file) == DOS_OK);
    drive_directory listing;
    TEST(disk->ops->directory(disk, &listing) == DOS_OK);
    TEST(listing.count == 2 && listing.free == 0);
    if (listing.count == 2) {
        TEST(entry_is(&listing.entries[0], "ONE", 'P', 2, false));
        TEST(entry_is(&listing.entries[1], "BIG", 'S', 5, false));
    }
    drive_directory_free(&listing);
    image_drive_free(disk);
    d64_image_free(&image);

    // A last block that ends before its data is read whole, as by a 1541
    bytes[257] = 1;
    TEST(d64_read(bytes, sizeof(bytes), &image, &problem));
    TEST(image.count == 1 && image.files[0].size == 2 * 254);
    d64_image_free(&image);

    TEST(!d64_read(bytes, 1000, &image, &problem) && problem != NULL);
    dir[3] = 40;                                // A track that is not there
    TEST(!d64_read(bytes, sizeof(bytes), &image, &problem));
}


// A disk whose directory is not there is "74,DRIVE NOT READY"
static void test_not_ready(void)
{
    drive* disk = dir_drive_new(in_dir("drv_no_such_dir"), false);
    drive_file* file;
    TEST(open_file(disk, "X", 'R', &file) == DOS_NOT_READY);
    drive_directory dir;
    TEST(disk->ops->directory(disk, &dir) == DOS_NOT_READY && dir.count == 0);
    dir_drive_free(disk);
}


void test_dirdrive(void)
{
    const char* argv0 = runtime.cmdline.argc ? runtime.cmdline.argv[0] : "";
    path_parts parts;
    path_split(&parts, argv0);
    char_range dir = path_directory(&parts);
    snprintf(test_dir, sizeof(test_dir), "%.*s", (int)dir.len, dir.str);
    drive* disk = dir_drive_new(test_dir, false);
    test_bytes(disk);
    test_text(disk);
    test_names(disk);
    test_commands(disk);
    dir_drive_free(disk);
    test_directory();
    test_embedded();
    test_read_only();
    test_d64();
    test_not_ready();
}
