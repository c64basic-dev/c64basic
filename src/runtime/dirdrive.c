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
#include "dirfs.h"


// A disk that is a native directory, as described in etc/disk.txt: the
// names of CBM files are looked up as for LOAD, with their type as their
// extension, and native paths are used as written; files of CBM names, and
// of the types P and U, are bytes, and other native paths are text in UTF-8.
// It keeps the rules for the native file system: it never formats, scratches
// only plain files directly in its directory, replaces a file by writing a
// new one first, and never renames over a file. The file system is that of
// dirfs.h, so an embedded disk, a directory in the memory, keeps the same
// rules


typedef struct dir_file dir_file;


// The disk
typedef struct {
    drive               base;
    const dir_fs_ops*   fs;         // The file system, and what it needs
    void*               fs_data;
    char*               prefix;     // The directory with a separator at its
                                    // end, or "" for the working directory
    char*               name;       // The name of the disk, or NULL for the
                                    // last part of its directory
    bool                read_only;  // Every change is "26,WRITE PROTECT ON"
    dir_file*           writing;    // The files open for writing
} dir_drive;


// A file open on it
struct dir_file {
    drive_file      base;
    void*           stream;     // On the file system of the disk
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


// What 'path' is on 'disk', following links
static dir_kind dir_kind_of(const dir_drive* disk, const char* path)
{
    return disk->fs->kind(disk->fs_data, path);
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
        if (dir_kind_of(disk, found->path) != dir_file_kind) {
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
        if (dir_kind_of(disk, list[i].path) != dir_file_kind) {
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
    bool ready = dir_kind_of(disk, dir) == dir_dir_kind;
    xfree(dir);
    return ready;
}


// A new file on 'disk' for 'fp'
static dir_file* dir_new_file(dir_drive* disk, void* stream, const dir_found* found,
                              bool writing)
{
    dir_file* file = (dir_file*)xmalloc(sizeof(dir_file));
    file->base.disk = &disk->base;
    file->base.type = found->type;
    file->stream = stream;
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
    dir_kind kind = dir_kind_of(disk, found.path);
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
    void* stream = disk->fs->open(disk->fs_data, temp ? temp : found.path, 'w');
    if (!stream) {
        code = dir_error(errno, true);
        xfree(found.path);
        xfree(old);
        xfree(temp);
        return code;
    }
    dir_file* file = dir_new_file(disk, stream, &found, true);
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
    if (disk->read_only && mode != 'R') {
        return DOS_WRITE_PROTECT;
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
    void* stream = disk->fs->open(disk->fs_data, found.path, mode == 'A' ? 'a' : 'r');
    if (!stream) {
        code = dir_error(errno, mode == 'A');
        xfree(found.path);
        return code;
    }
    *out = &dir_new_file(disk, stream, &found, mode == 'A')->base;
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
    dir_drive* disk = (dir_drive*)file->base.disk;
    return disk->fs->get(file->stream);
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
        dir_drive* disk = (dir_drive*)file->base.disk;
        return disk->fs->failed(file->stream) ? -DOS_READ_ERROR : DRIVE_END;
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
    dir_drive* disk = (dir_drive*)file->base.disk;
    char bytes[UTF8_MAX_UNITS];
    size_t len;
    if (!file->text) {
        if (ch > 255u) {
            return DOS_NOT_BYTE;
        }
        bytes[0] = (char)(unsigned char)ch;
        len = 1;
    } else {
        len = ch == 13u ? (bytes[0] = '\n', 1) : utf8_encode(bytes, (codepoint)ch);
    }
    return disk->fs->put(file->stream, bytes, len) ? DOS_OK : dir_error(errno, true);
}


static int dir_close(drive_file* base)
{
    dir_file* file = (dir_file*)base;
    dir_drive* disk = (dir_drive*)file->base.disk;
    int code = DOS_OK;
    if (!disk->fs->close(file->stream)) {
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
        if (code == DOS_OK && !disk->fs->rename(disk->fs_data, file->temp, file->path)) {
            code = dir_error(errno, true);
        }
        if (code != DOS_OK) {
            disk->fs->remove(disk->fs_data, file->temp);
        }
    }
    if (file->old && code == DOS_OK && disk->fs->may_scratch(disk->fs_data, file->old)) {
        disk->fs->remove(disk->fs_data, file->old);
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
    if (disk->read_only) {
        return DOS_WRITE_PROTECT;
    }
    dir_found found;
    if (dir_find(disk, spec, spec->type, &found) != DOS_OK) {
        return DOS_OK;
    }
    int code = DOS_OK;
    if (disk->fs->may_scratch(disk->fs_data, found.path) && !dir_is_writing(disk, found.path)) {
        if (disk->fs->remove(disk->fs_data, found.path)) {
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
    if (disk->read_only) {
        return DOS_WRITE_PROTECT;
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
    if (dir_kind_of(disk, path) != dir_none) {
        code = DOS_EXISTS;
    } else if (dir_is_writing(disk, from.path)) {
        code = DOS_WRITE_FILE_OPEN;
    } else if (!disk->fs->rename(disk->fs_data, from.path, path)) {
        code = dir_error(errno, true);
    }
    xfree(path);
    xfree(from.path);
    return code;
}


//-----------------------------------------------------------------------------
//  The directory
//-----------------------------------------------------------------------------

// The directory of the disk as a path to give the system: without the
// separator at its end, but "/" and "C:\" as they are, and "." for the
// working directory. Allocated
static char* dir_path(const dir_drive* disk)
{
    size_t len = strlen(disk->prefix);
    if (len == 0) {
        return dir_concat(".", range_n("", 0), "");
    }
    char* dir = dir_concat(disk->prefix, range_n("", 0), "");
    if (len > 1 && !(len == 3 && dir[1] == ':')) {
        dir[len - 1] = '\0';
    }
    return dir;
}


// Whether 'name' is all printable ASCII
static bool dir_is_ascii(char_range name)
{
    for (size_t i = 0; i < name.len; ++i) {
        unsigned char ch = (unsigned char)name.str[i];
        if (ch < 0x20u || ch > 0x7Eu) {
            return false;
        }
    }
    return true;
}


// The name a program opens 'file' by, the file 'path' of 'disk' with the
// type 'type' in '*type', as etc/disk.txt tells. A file with the extension
// of a type, as a CBM name gets when written, has its CBM name, its name
// without the extension and in upper case, if that finds this very file;
// any other file has its native name, with "./" before it if it would be
// taken as a CBM name, so a text file is read as text. Allocated
static char* dir_shown_name(const dir_drive* disk, const char* file, const char* path, char* type)
{
    char_range name = range_z(file);
    char ext_type = dir_type_of_ext(name);
    *type = ext_type ? ext_type : 'S';
    char_range base = range_n(name.str, ext_type ? name.len - 4 : name.len);
    bool upper = false;
    bool lower = false;
    for (size_t i = 0; i < base.len; ++i) {
        upper = upper || is_upper(base.str[i]);
        lower = lower || is_lower(base.str[i]);
    }
    if (ext_type && base.len > 0 && !(upper && lower) && dir_is_ascii(base)) {
        char* cbm = dir_concat("", base, "");
        for (size_t i = 0; i < base.len; ++i) {
            cbm[i] = to_upper(cbm[i]);
        }
        file_spec spec;
        dir_found found;
        if (fspec_parse_disk(&spec, range_n(cbm, base.len)) == fspec_ok
            && spec.kind == fspec_cbm && !spec.replace && !spec.type && !spec.mode
            && spec.name.len == base.len && !dir_bad_name(spec.name)
            && dir_find(disk, &spec, *type, &found) == DOS_OK) {
            bool same = strcmp(found.path, path) == 0;
            xfree(found.path);
            if (same) {
                return cbm;
            }
        }
        xfree(cbm);
    }
    // A native path is SEQ unless its extension says otherwise
    file_spec spec;
    bool native = fspec_parse_disk(&spec, name) == fspec_ok && spec.kind == fspec_native
               && spec.name.len == name.len;
    return dir_concat(native ? "" : "./", name, "");
}


// Whether the file 'name' is one a program could open, as the directory of
// a disk shows it: not hidden, and not a new file of dir_open_write() that is
// to replace another
static bool dir_is_shown(const char* name)
{
    size_t len = strlen(name);
    static const char temp_ext[] = ".c64tmp";
    size_t temp_len = sizeof(temp_ext) - 1;
    return name[0] != '.' && !(len > temp_len && strcmp(name + len - temp_len, temp_ext) == 0);
}


// What dir_add_entry() needs
typedef struct {
    const dir_drive*    disk;
    drive_directory*    dir;
    size_t              cap;
} dir_lister;


// Add the plain file 'file' of the directory of a disk to the directory
// being made, if it is shown
static void dir_add_entry(void* user, const char* file, uint64_t size, bool locked)
{
    dir_lister* lister = (dir_lister*)user;
    drive_directory* dir = lister->dir;
    if (!dir_is_shown(file)) {
        return;
    }
    if (dir->count == lister->cap) {
        lister->cap = lister->cap < 16 ? 16 : lister->cap * 2;
        dir->entries = (drive_entry*)xrealloc(dir->entries,
                                              alloc_mul(lister->cap, sizeof(drive_entry)));
    }
    char* path = dir_concat(lister->disk->prefix, range_z(file), "");
    drive_entry* entry = &dir->entries[dir->count++];
    entry->name = dir_shown_name(lister->disk, file, path, &entry->type);
    entry->blocks = size / 254u + (size % 254u != 0);
    entry->locked = locked;
    entry->open = dir_is_writing(lister->disk, path);
    xfree(path);
}


static int dir_directory(drive* base, drive_directory* dir)
{
    dir_drive* disk = (dir_drive*)base;
    dir->name = NULL;
    dir->id = NULL;
    dir->entries = NULL;
    dir->count = 0;
    dir->free = 0;
    if (!dir_ready(disk)) {
        return DOS_NOT_READY;
    }
    char* path = dir_path(disk);
    dir_lister lister = { disk, dir, 0 };
    bool listed = disk->fs->list(disk->fs_data, path, dir_add_entry, &lister);
    if (!listed) {
        xfree(path);
        drive_directory_free(dir);
        return DOS_READ_ERROR;
    }
    drive_directory_sort(dir);
    dir->name = disk->name ? dir_concat(disk->name, range_n("", 0), "")
                           : dir_disk_name_of(path);
    dir->id = dir_concat("00 2A", range_n("", 0), "");
    dir->free = disk->fs->free_bytes(disk->fs_data, path) / 254u;
    xfree(path);
    return DOS_OK;
}


static const drive_ops dir_ops = {
    dir_open, dir_read, dir_write, dir_close, dir_scratch, dir_rename, dir_directory
};


RT_STATIC drive* dir_drive_on(const dir_fs_ops* ops, void* fs, const char* path,
                              const char* name, bool read_only)
{
    dir_drive* disk = (dir_drive*)xmalloc(sizeof(dir_drive));
    disk->base.ops = &dir_ops;
    disk->fs = ops;
    disk->fs_data = fs;
    disk->writing = NULL;
    disk->read_only = read_only;
    disk->name = name ? dir_concat(name, range_n("", 0), "") : NULL;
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


RT_STATIC drive* dir_drive_new(const char* path, bool read_only)
{
    return dir_drive_on(dir_native_fs(), NULL, path, NULL, read_only);
}


RT_STATIC drive* mem_drive_new(const char* name, const drive_static_file* files, size_t count,
                               bool read_only)
{
    return dir_drive_on(mem_fs_ops(), mem_fs_new(files, count), ".", name, read_only);
}


RT_STATIC void dir_drive_free(drive* base)
{
    dir_drive* disk = (dir_drive*)base;
    if (disk->fs->free) {
        disk->fs->free(disk->fs_data);
    }
    xfree(disk->prefix);
    xfree(disk->name);
    xfree(disk);
}


// What dir_embedded_files() needs
typedef struct {
    void  (*each)(void* user, const char* name, uint64_t size);
    void* user;
} dir_embedder;


static void dir_embed_entry(void* user, const char* file, uint64_t size, bool locked)
{
    (void)locked;
    dir_embedder* embedder = (dir_embedder*)user;
    if (dir_is_shown(file)) {
        embedder->each(embedder->user, file, size);
    }
}


RT_STATIC bool dir_embedded_files(const char* dir,
                                  void (*each)(void* user, const char* name, uint64_t size),
                                  void* user)
{
    dir_embedder embedder = { each, user };
    return dir_native_fs()->list(NULL, dir, dir_embed_entry, &embedder);
}
