#include <common/cbuffer.h>
#include <common/filename.h>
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


// Does 'text' hold 'ch'?
static bool contains(char_range text, char ch)
{
    return memchr(text.str, ch, text.len) != NULL;
}


// Does 'text' hold something that makes it a native path: a directory
// separator or a lower-case letter?
static bool looks_native(char_range text)
{
    for (size_t i = 0; i < text.len; ++i) {
        char ch = text.str[i];
        if (is_dirsep(ch) || is_lower(ch)) {
            return true;
        }
    }
    return false;
}


// Length of a CBM prefix at the start of 'text': an optional '@', optional
// digits and a ':'. 0 if there is none
static size_t cbm_prefix_len(char_range text)
{
    size_t i = 0;
    if (i < text.len && text.str[i] == '@') {
        ++i;
    }
    while (i < text.len && is_digit(text.str[i])) {
        ++i;
    }
    return (i < text.len && text.str[i] == ':') ? i + 1 : 0;
}


// Does 'text' start with a Windows drive, such as "C:"?
static bool has_drive(char_range text)
{
    return text.len >= 2 && is_alpha(text.str[0]) && text.str[1] == ':';
}


// Length of the part of 'text' before the first ','
static size_t before_comma(char_range text)
{
    const char* comma = (const char*)memchr(text.str, ',', text.len);
    return comma ? (size_t)(comma - text.str) : text.len;
}


// Take one suffix from the start of 'rest', which follows a ','. Its first
// letter must be one of 'allowed', in either case; the rest of it is ignored.
// Returns '\0' if it is not
static char take_suffix(char_range* rest, const char* allowed)
{
    size_t len = before_comma(*rest);
    char letter = len ? to_upper(rest->str[0]) : '\0';
    rest->str += len;
    rest->len -= len;
    return (letter && strchr(allowed, letter)) ? letter : '\0';
}


// Parse the type and mode after the name of a CBM name. 'rest' starts at
// the ',' after the name, or is empty
static fspec_result parse_suffixes(file_spec* spec, char_range rest)
{
    if (rest.len == 0) {
        return fspec_ok;
    }
    ++rest.str;
    --rest.len;
    spec->type = take_suffix(&rest, "PSUL");
    if (spec->type == '\0') {
        return fspec_bad_suffix;
    }
    if (rest.len == 0) {
        return fspec_ok;
    }
    ++rest.str;
    --rest.len;
    spec->mode = take_suffix(&rest, "RWAM");
    if (spec->mode == '\0' || rest.len) {
        return fspec_bad_suffix;
    }
    return fspec_ok;
}


// Split a file name into its parts, as described in etc/filenames.txt. Only
// the name before the first ',' decides whether it is a native path, so
// suffixes may be in lower case
fspec_result fspec_parse(file_spec* spec, char_range text)
{
    spec->kind    = fname_cbm;
    spec->name    = text;
    spec->replace = false;
    spec->type    = '\0';
    spec->mode    = '\0';

    if (contains(text, '\0')) {
        return fspec_nul;
    }

    size_t prefix = cbm_prefix_len(text);
    char_range rest = range_n(text.str + prefix, text.len - prefix);
    if (prefix == 0) {
        bool drive = has_drive(text);
        if (drive || looks_native(range_n(text.str, before_comma(text)))) {
            spec->kind = fname_native;
            char_range after = drive ? range_n(text.str + 2, text.len - 2) : text;
            return contains(after, ':') ? fspec_colon : fspec_ok;
        }
    } else {
        spec->replace = text.str[0] == '@';
    }

    spec->name = range_n(rest.str, before_comma(rest));
    if (spec->name.len == 0) {
        return fspec_empty;
    }
    if (contains(spec->name, ':')) {
        return fspec_colon;
    }
    return parse_suffixes(spec, range_n(rest.str + spec->name.len,
                                        rest.len - spec->name.len));
}


// Description of a problem found by fspec_parse()
const char* fspec_problem(fspec_result result)
{
    switch (result) {
        case fspec_ok        : return "no problem";
        case fspec_empty     : return "missing file name";
        case fspec_colon     : return "':' is only allowed after a drive";
        case fspec_nul       : return "file name contains a NUL character";
        case fspec_bad_suffix: return "bad file type or mode after ','";
        default              : return "(bad)";
    }
}


// Is a native path absolute, or relative to the root or a drive, so that it
// is not looked up in a directory?
static bool is_rooted(char_range path)
{
    if (path.len && is_dirsep(path.str[0])) {
        return true;
    }
#ifdef FSYS_MICROSOFT
    return has_drive(path);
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


// Path being tried. Static, so it is not lost when an error goes on at
// common.on_error while it is in use
static char_buffer tried;


// Try to open 'dir' + 'name' + 'ext', in lower case if 'lower'. On success
// the path is made permanent
static bool try_open(io_file* file, char_range dir, char_range name,
                     const char* ext, bool lower)
{
    cbuf_clear(&tried);
    cbuf_putr(&tried, dir);
    for (size_t i = 0; i < name.len; ++i) {
        cbuf_putc(&tried, lower ? to_lower(name.str[i]) : name.str[i]);
    }
    for (const char* pos = ext; *pos; ++pos) {
        cbuf_putc(&tried, lower ? to_lower(*pos) : *pos);
    }
    if (!io_open(file, cbuf_getz(&tried), io_read_bin | io_missing_ok)) {
        return false;
    }
    file->path = ustr_get_r(cbuf_getr(&tried))->text.str;
    return true;
}


// Open a program, looking for it as described in etc/filenames.txt
bool open_program(io_file* file, const file_spec* spec, char_range dir)
{
    if (spec->kind == fname_native) {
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
