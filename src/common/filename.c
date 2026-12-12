#include <common/cbuffer.h>
#include <common/filename.h>
#include <common/init.h>
#include <common/io.h>
#include <common/ustring.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>


// Directory separator in a native path?
static inline bool is_dirsep(char ch)
{
    return ch == '/' || ch == '\\';
}


// Is a native path absolute, or relative to the root or a drive, so that it
// is not looked up in a directory?
static bool is_rooted(char_range path)
{
    if (path.len && is_dirsep(path.str[0])) {
        return true;
    }
#ifdef FSYS_MICROSOFT
    return path.len >= 2 && is_alpha(path.str[0]) && path.str[1] == ':';
#else
    return false;
#endif
}


// Does 'name' end with 'ext', in either case?
static bool ends_with(char_range name, const char* ext)
{
    size_t len = strlen(ext);
    return name.len >= len
        && iequals_rz(range_n(name.str + name.len - len, len), ext);
}


// Try to open 'dir' + 'name' + 'ext', in lower case if 'lower'. On success
// the path is made permanent
static bool try_open(io_file* file, char_range dir, char_range name,
                     const char* ext, bool lower)
{
    cbuf_clear(&common.fspec.tried);
    cbuf_putr(&common.fspec.tried, dir);
    for (size_t i = 0; i < name.len; ++i) {
        cbuf_putc(&common.fspec.tried, lower ? to_lower(name.str[i]) : name.str[i]);
    }
    for (const char* pos = ext; *pos; ++pos) {
        cbuf_putc(&common.fspec.tried, lower ? to_lower(*pos) : *pos);
    }
    if (!io_open(file, cbuf_getz(&common.fspec.tried), io_read_bin | io_missing_ok)) {
        return false;
    }
    file->path = ustr_get_r(cbuf_getr(&common.fspec.tried))->text.str;
    return true;
}


// Open a program, looking for it as described in doc/filenames.txt
bool fspec_open(io_file* file, const file_spec* spec, char_range dir)
{
    if (spec->kind == fspec_native) {
        if (is_rooted(spec->name)) {
            dir = range_n("", 0);
        }
        return try_open(file, dir, spec->name, "", false);
    }

    // A CBM name is tried as written, then in lower case if that differs
    static const char* const extensions[] = { ".BAS", ".PRG", "" };
    bool has_ext = ends_with(spec->name, ".BAS") || ends_with(spec->name, ".PRG");
    bool has_upper = false;
    for (size_t i = 0; i < spec->name.len; ++i) {
        has_upper = has_upper || is_upper(spec->name.str[i]);
    }

    for (int lower = 0; lower <= (has_upper ? 1 : 0); ++lower) {
        if (has_ext) {
            if (try_open(file, dir, spec->name, "", lower != 0)) {
                return true;
            }
            continue;
        }
        for (size_t i = 0; i < elements(extensions); ++i) {
            if (try_open(file, dir, spec->name, extensions[i], lower != 0)) {
                return true;
            }
        }
    }
    return false;
}
