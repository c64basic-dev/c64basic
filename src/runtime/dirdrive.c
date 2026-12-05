#include "features.h"   // IWYU pragma: keep (must come first)

#include <runtime/alloc.h>
#include <runtime/char.h>
#include <runtime/chars.h>
#include <runtime/drive.h>
#include <runtime/filespec.h>
#include <runtime/types.h>
#include <runtime/unicode.h>
#include <runtime/utf8.h>
#include <runtime/util.h>
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>


// A disk that is a native directory, as described in etc/disk.txt: the
// names of CBM files are looked up as for LOAD, with their type as their
// extension, and native paths are used as written; files of CBM names, and
// of the types P and U, are bytes, and other native paths are text in UTF-8.
// It keeps the rules for the native file system: it never formats, scratches
// only plain files directly in its directory, replaces a file by writing a
// new one first, and never renames over a file


typedef struct dir_file dir_file;


// The disk
typedef struct {
    drive       base;
    char*       prefix;     // The directory with a separator at its end, or
                            // "" for the working directory
    dir_file*   writing;    // The files open for writing
} dir_drive;


// A file open on it
struct dir_file {
    drive_file      base;
    FILE*           fp;
    bool            text;       // UTF-8, otherwise bytes
    char*           path;       // The file
    char*           temp;       // When replacing: the new file, which takes the
                                // place of 'path' when closed; otherwise NULL
    char*           old;        // When replacing a file of another type: that
                                // file, which is removed when closed
    dir_file*       next;       // In dir_drive.writing, if writing
    bool            writing;
    unsigned char   back[UTF8_MAX_UNITS];  // Bytes put back after a bad
    int             back_len;              // sequence of UTF-8
};


// What a name in the native file system is
typedef enum {
    dir_none,       // Nothing
    dir_file_kind,  // A file, or a link to one
    dir_dir_kind,   // A directory
    dir_other,      // Anything else
} dir_kind;


// What 'path' is, following links
static dir_kind dir_kind_of(const char* path)
{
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


// Whether 'path' itself, not what a link points to, may be scratched: a file
// or a link, never a directory
static bool dir_may_scratch(const char* path)
{
#ifdef _WIN32
    return dir_kind_of(path) == dir_file_kind;
#else
    struct stat info;
    if (lstat(path, &info) != 0) {
        return false;
    }
    return S_ISREG(info.st_mode) || S_ISLNK(info.st_mode);
#endif
}


// The code of the 1541 for 'error', from errno, when 'writing' or not
static int dir_error(int error, bool writing)
{
    switch (error) {
        case EACCES:
        case EPERM:
#ifdef EROFS
        case EROFS:
#endif
            return writing ? DOS_WRITE_PROTECT : DOS_READ_ERROR;
        case ENOSPC:
#ifdef EDQUOT
        case EDQUOT:
#endif
            return DOS_DISK_FULL;
        default:
            return writing ? DOS_WRITE_ERROR : DOS_READ_ERROR;
    }
}


// A new string: 'a', 'b' and 'c' after each other
static char* dir_concat(const char* a, char_range b, const char* c)
{
    size_t la = strlen(a);
    size_t lc = strlen(c);
    char* str = (char*)xmalloc(la + b.len + lc + 1);
    memcpy(str, a, la);
    memcpy(str + la, b.str, b.len);
    memcpy(str + la + b.len, c, lc + 1);
    return str;
}


// The type an extension of 'name' means: .PRG, .SEQ, .USR or .REL in either
// case, or '\0'
static char dir_type_of_ext(char_range name)
{
    static const char* const exts[] = { ".PRG", ".SEQ", ".USR", ".REL" };
    static const char types[] = "PSUL";
    if (name.len < 4) {
        return '\0';
    }
    for (size_t i = 0; i < 4; ++i) {
        size_t j = 0;
        while (j < 4 && to_upper(name.str[name.len - 4 + j]) == exts[i][j]) {
            ++j;
        }
        if (j == 4) {
            return types[i];
        }
    }
    return '\0';
}


// The extension for 'type', in lower case if 'lower'
static const char* dir_ext(char type, bool lower)
{
    switch (type) {
        case 'P': return lower ? ".prg" : ".PRG";
        case 'S': return lower ? ".seq" : ".SEQ";
        case 'U': return lower ? ".usr" : ".USR";
        case 'L': return lower ? ".rel" : ".REL";
        default:  return "";
    }
}


// Whether 'name', a CBM name, cannot be a file on every system, as etc/disk.txt
// tells: a character Windows does not allow, or a control character, a name
// Windows keeps for a device, or a space or point at the end
static bool dir_bad_name(char_range name)
{
    for (size_t i = 0; i < name.len; ++i) {
        unsigned char ch = (unsigned char)name.str[i];
        if (ch < 0x20u || ch == 0x7Fu || strchr("*?\"<>|:\\/", ch)) {
            return true;
        }
    }
    if (name.len == 0 || name.str[name.len - 1] == ' ' || name.str[name.len - 1] == '.') {
        return true;
    }
    static const char* const devices[] = { "CON", "PRN", "AUX", "NUL" };
    size_t base = 0;
    while (base < name.len && name.str[base] != '.') {
        ++base;
    }
    for (size_t i = 0; i < 4; ++i) {
        if (base == 3 && to_upper(name.str[0]) == devices[i][0]
            && to_upper(name.str[1]) == devices[i][1] && to_upper(name.str[2]) == devices[i][2]) {
            return true;
        }
    }
    if (base == 4 && is_digit(name.str[3]) && name.str[3] != '0') {
        char a = to_upper(name.str[0]);
        char b = to_upper(name.str[1]);
        char c = to_upper(name.str[2]);
        if ((a == 'C' && b == 'O' && c == 'M') || (a == 'L' && b == 'P' && c == 'T')) {
            return true;
        }
    }
    return false;
}


// Whether 'path' is rooted, so it is not looked up in the directory
static bool dir_rooted(char_range path)
{
    if (path.len >= 1 && (path.str[0] == '/' || path.str[0] == '\\')) {
        return true;
    }
    return path.len >= 2 && is_alpha(path.str[0]) && path.str[1] == ':';
}


// Whether 'path' has a directory separator
static bool dir_has_sep(char_range path)
{
    return memchr(path.str, '/', path.len) || memchr(path.str, '\\', path.len);
}


// A file found by name: its path and type, and whether it is text
typedef struct {
    char*   path;
    char    type;
    bool    text;
} dir_found;


// The candidates for a CBM name, in the order they are tried, as for LOAD:
// as written, then in lower case; with the extension of each type, and then
// none, a SEQ file; unless the name has an extension of a type already
static size_t dir_candidates(const dir_drive* disk, char_range name, dir_found* out)
{
    size_t count = 0;
    char ext_type = dir_type_of_ext(name);
    char* lower = (char*)xmalloc(name.len + 1);
    for (size_t i = 0; i < name.len; ++i) {
        char ch = name.str[i];
        lower[i] = is_upper(ch) ? (char)(ch - 'A' + 'a') : ch;
    }
    for (int pass = 0; pass < 2; ++pass) {
        char_range base = pass == 0 ? name : range_n(lower, name.len);
        if (ext_type) {
            out[count].path = dir_concat(disk->prefix, base, "");
            out[count++].type = ext_type;
        } else {
            for (const char* type = "SPUL"; *type; ++type) {
                out[count].path = dir_concat(disk->prefix, base, dir_ext(*type, pass == 1));
                out[count++].type = *type;
            }
            out[count].path = dir_concat(disk->prefix, base, "");
            out[count++].type = 'S';
        }
    }
    xfree(lower);
    for (size_t i = 0; i < count; ++i) {
        out[i].text = false;
    }
    return count;
}


// Free the paths of 'count' candidates, but the one at 'keep', if any
static void dir_free_candidates(dir_found* list, size_t count, size_t keep)
{
    for (size_t i = 0; i < count; ++i) {
        if (i != keep) {
            xfree(list[i].path);
        }
    }
}


// Find the file of 'spec' of 'type', or of any type if '\0'. Gives
// DOS_NOT_FOUND, DOS_TYPE_MISMATCH if only one of another type is there, or
// DOS_OK with the file in 'found'
static int dir_find(const dir_drive* disk, const file_spec* spec, char type, dir_found* found)
{
    if (spec->kind == fspec_native) {
        bool rooted = dir_rooted(spec->name);
        found->path = dir_concat(rooted ? "" : disk->prefix, spec->name, "");
        char ext_type = dir_type_of_ext(spec->name);
        found->type = type ? type : ext_type ? ext_type : 'S';
        found->text = !ext_type && found->type == 'S';
        if (dir_kind_of(found->path) != dir_file_kind) {
            xfree(found->path);
            return DOS_NOT_FOUND;
        }
        if (ext_type && type && ext_type != type) {
            xfree(found->path);
            return DOS_TYPE_MISMATCH;
        }
        return DOS_OK;
    }
    dir_found list[10];
    size_t count = dir_candidates(disk, spec->name, list);
    size_t other = count;
    for (size_t i = 0; i < count; ++i) {
        if (dir_kind_of(list[i].path) != dir_file_kind) {
            continue;
        }
        if (!type || list[i].type == type) {
            *found = list[i];
            dir_free_candidates(list, count, i);
            return DOS_OK;
        }
        if (other == count) {
            other = i;
        }
    }
    dir_free_candidates(list, count, count);
    return other < count ? DOS_TYPE_MISMATCH : DOS_NOT_FOUND;
}


// Whether 'path' is open for writing on 'disk'
static bool dir_is_writing(const dir_drive* disk, const char* path)
{
    for (const dir_file* file = disk->writing; file; file = file->next) {
        if (strcmp(file->path, path) == 0) {
            return true;
        }
    }
    return false;
}


// Whether the directory of the disk is there
static bool dir_ready(const dir_drive* disk)
{
    if (disk->prefix[0] == '\0') {
        return true;
    }
    size_t len = strlen(disk->prefix);
    char* dir = (char*)xmalloc(len + 2);
    memcpy(dir, disk->prefix, len + 1);
    // "/" stays "/", and "C:\" stays "C:\"
    if (len > 1 && !(len == 3 && dir[1] == ':')) {
        dir[len - 1] = '\0';
    }
    bool ready = dir_kind_of(dir) == dir_dir_kind;
    xfree(dir);
    return ready;
}


// A new file on 'disk' for 'fp'
static dir_file* dir_new_file(dir_drive* disk, FILE* fp, const dir_found* found, bool writing)
{
    dir_file* file = (dir_file*)xmalloc(sizeof(dir_file));
    file->base.disk = &disk->base;
    file->base.type = found->type;
    file->fp = fp;
    file->text = found->text;
    file->path = found->path;
    file->temp = NULL;
    file->old = NULL;
    file->writing = writing;
    file->next = NULL;
    file->back_len = 0;
    if (writing) {
        file->next = disk->writing;
        disk->writing = file;
    }
    return file;
}


// Open a file for writing, as dir_open() does
static int dir_open_write(dir_drive* disk, const file_spec* spec, char type, bool replace,
                          drive_file** out)
{
    dir_found found;
    int code = dir_find(disk, spec, '\0', &found);
    char* old = NULL;
    if (code != DOS_NOT_FOUND) {
        if (!replace) {
            if (code == DOS_OK) {
                xfree(found.path);
            }
            return DOS_EXISTS;
        }
        if (code == DOS_OK) {
            old = found.path;
        }
    }
    // The new file: a CBM name gets the extension of its type, in its case
    if (spec->kind == fspec_native) {
        bool rooted = dir_rooted(spec->name);
        found.path = dir_concat(rooted ? "" : disk->prefix, spec->name, "");
        char ext_type = dir_type_of_ext(spec->name);
        found.type = type;
        found.text = !ext_type && type == 'S';
        if (ext_type && ext_type != type) {
            xfree(found.path);
            xfree(old);
            return DOS_TYPE_MISMATCH;
        }
    } else {
        char ext_type = dir_type_of_ext(spec->name);
        found.path = dir_concat(disk->prefix, spec->name, ext_type ? "" : dir_ext(type, false));
        found.type = type;
        found.text = false;
    }
    dir_kind kind = dir_kind_of(found.path);
    if (kind == dir_dir_kind || kind == dir_other) {
        xfree(found.path);
        xfree(old);
        return DOS_EXISTS;      // A directory is never replaced
    }
    if (dir_is_writing(disk, found.path) || (old && dir_is_writing(disk, old))) {
        xfree(found.path);
        xfree(old);
        return DOS_WRITE_FILE_OPEN;
    }
    char* temp = NULL;
    if (old || kind == dir_file_kind) {
        temp = dir_concat(found.path, range_n("", 0), ".c64tmp");
    }
    FILE* fp = fopen(temp ? temp : found.path, "wb");
    if (!fp) {
        code = dir_error(errno, true);
        xfree(found.path);
        xfree(old);
        xfree(temp);
        return code;
    }
    dir_file* file = dir_new_file(disk, fp, &found, true);
    file->temp = temp;
    if (old && strcmp(old, found.path) != 0) {
        file->old = old;
    } else {
        xfree(old);
    }
    *out = &file->base;
    return DOS_OK;
}


static int dir_open(drive* base, const file_spec* spec, char type, char mode, bool replace,
                    drive_file** out)
{
    dir_drive* disk = (dir_drive*)base;
    *out = NULL;
    if (spec->kind == fspec_cbm && dir_bad_name(spec->name)) {
        return DOS_SYNTAX_NAME;
    }
    if (!dir_ready(disk)) {
        return DOS_NOT_READY;
    }
    if (mode == 'W') {
        return dir_open_write(disk, spec, type ? type : 'S', replace, out);
    }
    dir_found found;
    int code = dir_find(disk, spec, type, &found);
    if (code != DOS_OK) {
        return code;
    }
    if (dir_is_writing(disk, found.path)) {
        xfree(found.path);
        return DOS_WRITE_FILE_OPEN;
    }
    FILE* fp = fopen(found.path, mode == 'A' ? "ab" : "rb");
    if (!fp) {
        code = dir_error(errno, mode == 'A');
        xfree(found.path);
        return code;
    }
    *out = &dir_new_file(disk, fp, &found, mode == 'A')->base;
    return DOS_OK;
}


// The next byte of 'file', those put back first, or -1 at the end
static int dir_byte(dir_file* file)
{
    if (file->back_len > 0) {
        int ch = file->back[0];
        --file->back_len;
        memmove(file->back, file->back + 1, (size_t)file->back_len);
        return ch;
    }
    int ch = fgetc(file->fp);
    return ch == EOF ? -1 : ch;
}


// Put 'len' bytes back, to be read again before those already put back,
// which came after them
static void dir_unread(dir_file* file, const char* bytes, size_t len)
{
    assert((size_t)file->back_len + len <= sizeof(file->back));
    memmove(file->back + len, file->back, (size_t)file->back_len);
    memcpy(file->back, bytes, len);
    file->back_len += (int)len;
}


static int32_t dir_read(drive_file* base)
{
    dir_file* file = (dir_file*)base;
    int ch = dir_byte(file);
    if (ch < 0) {
        return ferror(file->fp) ? -DOS_READ_ERROR : DRIVE_END;
    }
    if (!file->text) {
        return ch;
    }
    if (ch == '\r') {
        int next = dir_byte(file);
        if (next >= 0 && next != '\n') {
            char byte = (char)next;
            dir_unread(file, &byte, 1);
        }
        return 13;
    }
    if (ch == '\n') {
        return 13;
    }
    if (ch < 0x80) {
        return ch;
    }
    // UTF-8. What is not valid is U+FFFD, the replacement character, as
    // utf8_decode_lenient() reads it: the first byte and the continuation
    // bytes after it
    char bytes[UTF8_MAX_UNITS];
    size_t len = 0;
    bytes[len++] = (char)ch;
    int more = (ch & 0xE0) == 0xC0 ? 1 : (ch & 0xF0) == 0xE0 ? 2 : (ch & 0xF8) == 0xF0 ? 3 : 0;
    while (more-- > 0) {
        int next = dir_byte(file);
        if (next < 0) {
            break;
        }
        bytes[len++] = (char)next;
    }
    codepoint code;
    if (utf8_decode(&code, bytes, len) == len) {
        return (int32_t)code;
    }
    size_t taken = 1;
    while (taken < len && ((unsigned char)bytes[taken] & 0xC0u) == 0x80u) {
        ++taken;
    }
    if (taken < len) {
        dir_unread(file, bytes + taken, len - taken);
        return (int32_t)REPLACEMENT_CHARACTER;
    }
    for (;;) {
        int next = dir_byte(file);
        if (next < 0) {
            break;
        }
        if ((next & 0xC0) != 0x80) {
            char byte = (char)next;
            dir_unread(file, &byte, 1);
            break;
        }
    }
    return (int32_t)REPLACEMENT_CHARACTER;
}


static int dir_write(drive_file* base, uint32_t ch)
{
    dir_file* file = (dir_file*)base;
    if (!file->text) {
        if (ch > 255u) {
            return DOS_NOT_BYTE;
        }
        return fputc((int)ch, file->fp) == EOF ? dir_error(errno, true) : DOS_OK;
    }
    char bytes[UTF8_MAX_UNITS];
    size_t len = ch == 13u ? (bytes[0] = '\n', 1) : utf8_encode(bytes, (codepoint)ch);
    return fwrite(bytes, 1, len, file->fp) == len ? DOS_OK : dir_error(errno, true);
}


static int dir_close(drive_file* base)
{
    dir_file* file = (dir_file*)base;
    dir_drive* disk = (dir_drive*)file->base.disk;
    int code = DOS_OK;
    if (fclose(file->fp) != 0) {
        code = dir_error(errno, file->writing);
    }
    if (file->writing) {
        for (dir_file** link = &disk->writing; *link; link = &(*link)->next) {
            if (*link == file) {
                *link = file->next;
                break;
            }
        }
    }
    if (file->temp) {
        if (code == DOS_OK) {
#ifdef _WIN32
            remove(file->path);     // rename() does not replace on Windows
#endif
            if (rename(file->temp, file->path) != 0) {
                code = dir_error(errno, true);
            }
        }
        if (code != DOS_OK) {
            remove(file->temp);
        }
    }
    if (file->old && code == DOS_OK && dir_may_scratch(file->old)) {
        remove(file->old);
    }
    xfree(file->path);
    xfree(file->temp);
    xfree(file->old);
    xfree(file);
    return code;
}


static int dir_scratch(drive* base, const file_spec* spec, size_t* count)
{
    dir_drive* disk = (dir_drive*)base;
    *count = 0;
    if (spec->kind == fspec_cbm ? dir_bad_name(spec->name)
                                : dir_has_sep(spec->name) || dir_rooted(spec->name)) {
        return DOS_SYNTAX_NAME;
    }
    if (!dir_ready(disk)) {
        return DOS_NOT_READY;
    }
    dir_found found;
    if (dir_find(disk, spec, spec->type, &found) != DOS_OK) {
        return DOS_OK;
    }
    int code = DOS_OK;
    if (dir_may_scratch(found.path) && !dir_is_writing(disk, found.path)) {
        if (remove(found.path) == 0) {
            *count = 1;
        } else {
            code = dir_error(errno, true);
        }
    }
    xfree(found.path);
    return code;
}


static int dir_rename(drive* base, const file_spec* new_name, const file_spec* old)
{
    dir_drive* disk = (dir_drive*)base;
    bool bad_new = new_name->kind == fspec_cbm ? dir_bad_name(new_name->name)
                                               : dir_has_sep(new_name->name)
                                                 || dir_rooted(new_name->name);
    if (bad_new || (old->kind == fspec_cbm && dir_bad_name(old->name))) {
        return DOS_SYNTAX_NAME;
    }
    if (!dir_ready(disk)) {
        return DOS_NOT_READY;
    }
    dir_found from;
    if (dir_find(disk, old, '\0', &from) != DOS_OK) {
        return DOS_NOT_FOUND;
    }
    dir_found there;
    if (dir_find(disk, new_name, '\0', &there) == DOS_OK) {
        xfree(there.path);
        xfree(from.path);
        return DOS_EXISTS;
    }
    // A CBM name keeps the type of the file, as its extension
    char* path;
    if (new_name->kind == fspec_cbm) {
        bool has_ext = dir_type_of_ext(new_name->name) != '\0';
        bool plain = dir_type_of_ext(range_z(from.path)) == '\0';
        path = dir_concat(disk->prefix, new_name->name,
                          has_ext || plain ? "" : dir_ext(from.type, false));
    } else {
        path = dir_concat(disk->prefix, new_name->name, "");
    }
    int code = DOS_OK;
    if (dir_kind_of(path) != dir_none) {
        code = DOS_EXISTS;
    } else if (dir_is_writing(disk, from.path)) {
        code = DOS_WRITE_FILE_OPEN;
    } else if (rename(from.path, path) != 0) {
        code = dir_error(errno, true);
    }
    xfree(path);
    xfree(from.path);
    return code;
}


static const drive_ops dir_ops = {
    dir_open, dir_read, dir_write, dir_close, dir_scratch, dir_rename
};


RT_STATIC drive* dir_drive_new(const char* path)
{
    dir_drive* disk = (dir_drive*)xmalloc(sizeof(dir_drive));
    disk->base.ops = &dir_ops;
    disk->writing = NULL;
    size_t len = strlen(path);
    if (len == 0 || strcmp(path, ".") == 0) {
        disk->prefix = dir_concat("", range_n("", 0), "");
    } else {
        char last = path[len - 1];
        bool sep = last == '/' || last == '\\';
        disk->prefix = dir_concat(path, range_n("", 0), sep ? "" : "/");
    }
    return &disk->base;
}


RT_STATIC void dir_drive_free(drive* base)
{
    dir_drive* disk = (dir_drive*)base;
    xfree(disk->prefix);
    xfree(disk);
}
