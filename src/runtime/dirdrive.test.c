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


// A disk whose directory is not there is "74,DRIVE NOT READY"
static void test_not_ready(void)
{
    drive* disk = dir_drive_new(in_dir("drv_no_such_dir"));
    drive_file* file;
    TEST(open_file(disk, "X", 'R', &file) == DOS_NOT_READY);
    dir_drive_free(disk);
}


void test_dirdrive(void)
{
    const char* argv0 = runtime.cmdline.argc ? runtime.cmdline.argv[0] : "";
    path_parts parts;
    path_split(&parts, argv0);
    char_range dir = path_directory(&parts);
    snprintf(test_dir, sizeof(test_dir), "%.*s", (int)dir.len, dir.str);
    drive* disk = dir_drive_new(test_dir);
    test_bytes(disk);
    test_text(disk);
    test_names(disk);
    test_commands(disk);
    dir_drive_free(disk);
    test_not_ready();
}
