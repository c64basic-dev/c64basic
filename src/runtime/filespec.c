#include <runtime/char.h>
#include <runtime/chars.h>
#include <runtime/filespec.h>
#include <runtime/types.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>


// Directory separator in a native path?
static bool fspec_is_dirsep(char ch)
{
    return ch == '/' || ch == '\\';
}


// Does 'text' hold 'ch'?
static bool fspec_contains(char_range text, char ch)
{
    return memchr(text.str, ch, text.len) != NULL;
}


// Does 'text' hold something that makes it a native path: a directory
// separator or a lower-case letter?
static bool fspec_looks_native(char_range text)
{
    for (size_t i = 0; i < text.len; ++i) {
        char ch = text.str[i];
        if (fspec_is_dirsep(ch) || is_lower(ch)) {
            return true;
        }
    }
    return false;
}


// Length of a CBM prefix at the start of 'text': an optional '@', optional
// digits and a ':'. 0 if there is none
static size_t fspec_cbm_prefix_len(char_range text)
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
static bool fspec_has_drive(char_range text)
{
    return text.len >= 2 && is_alpha(text.str[0]) && text.str[1] == ':';
}


// Length of the part of 'text' before the first ','
static size_t fspec_before_comma(char_range text)
{
    const char* comma = (const char*)memchr(text.str, ',', text.len);
    return comma ? (size_t)(comma - text.str) : text.len;
}


// Take one suffix from the start of 'rest', which follows a ','. Its first
// letter must be one of 'allowed', in either case; the rest of it is ignored.
// Returns '\0' if it is not
static char fspec_take_suffix(char_range* rest, const char* allowed)
{
    size_t len = fspec_before_comma(*rest);
    char letter = len ? to_upper(rest->str[0]) : '\0';
    rest->str += len;
    rest->len -= len;
    return (letter && strchr(allowed, letter)) ? letter : '\0';
}


// Parse the type and mode after the name of a CBM name. 'rest' starts at
// the ',' after the name, or is empty
static fspec_result fspec_parse_suffixes(file_spec* spec, char_range rest)
{
    if (rest.len == 0) {
        return fspec_ok;
    }
    ++rest.str;
    --rest.len;
    // A mode alone, as in "NAME,W", is allowed too, as on the C64; the
    // letters of types and modes are not the same
    char_range first = rest;
    spec->type = fspec_take_suffix(&rest, "PSUL");
    if (spec->type == '\0') {
        spec->mode = fspec_take_suffix(&first, "RWAM");
        return spec->mode != '\0' && first.len == 0 ? fspec_ok : fspec_bad_suffix;
    }
    if (rest.len == 0) {
        return fspec_ok;
    }
    ++rest.str;
    --rest.len;
    spec->mode = fspec_take_suffix(&rest, "RWAM");
    if (spec->mode == '\0' || rest.len) {
        return fspec_bad_suffix;
    }
    return fspec_ok;
}


// The letter of a suffix at the end of 'name', a ',' and one letter, in
// upper case; '\0' if there is none, or nothing would be left before it
static char fspec_last_suffix(char_range name)
{
    if (name.len < 3 || name.str[name.len - 2] != ',') {
        return '\0';
    }
    return to_upper(name.str[name.len - 1]);
}


// Take a type, or a type and a mode, from the end of the native path in
// 'spec', each a single letter after a ',', in either case, if they are
// there. A mode alone is not a suffix
static void fspec_native_suffixes(file_spec* spec)
{
    char_range name = spec->name;
    char last = fspec_last_suffix(name);
    if (last == '\0') {
        return;
    }
    if (strchr("RWAM", last)) {
        char type = fspec_last_suffix(range_n(name.str, name.len - 2));
        if (type == '\0' || !strchr("PSUL", type)) {
            return;
        }
        spec->type = type;
        spec->mode = last;
        name.len -= 4;
    } else if (strchr("PSUL", last)) {
        spec->type = last;
        name.len -= 2;
    } else {
        return;
    }
    spec->name = name;
}


// Split a file name into its parts, as described in etc/filenames.txt. Only
// the name before the first ',' decides whether it is a native path, so
// suffixes may be in lower case
static fspec_result fspec_parse_any(file_spec* spec, char_range text, bool disk)
{
    spec->kind    = fspec_cbm;
    spec->name    = text;
    spec->replace = false;
    spec->type    = '\0';
    spec->mode    = '\0';

    if (fspec_contains(text, '\0')) {
        return fspec_nul;
    }

    size_t prefix = fspec_cbm_prefix_len(text);
    char_range rest = range_n(text.str + prefix, text.len - prefix);
    if (prefix == 0) {
        bool drive = fspec_has_drive(text);
        if (drive || fspec_looks_native(range_n(text.str, fspec_before_comma(text)))) {
            spec->kind = fspec_native;
            char_range after = drive ? range_n(text.str + 2, text.len - 2) : text;
            if (fspec_contains(after, ':')) {
                return fspec_colon;
            }
            if (disk) {
                fspec_native_suffixes(spec);
            }
            return fspec_ok;
        }
    } else {
        spec->replace = text.str[0] == '@';
    }

    spec->name = range_n(rest.str, fspec_before_comma(rest));
    if (spec->name.len == 0) {
        return fspec_empty;
    }
    if (fspec_contains(spec->name, ':')) {
        return fspec_colon;
    }
    return fspec_parse_suffixes(spec, range_n(rest.str + spec->name.len,
                                        rest.len - spec->name.len));
}


RT_STATIC fspec_result fspec_parse(file_spec* spec, char_range text)
{
    return fspec_parse_any(spec, text, false);
}


RT_STATIC fspec_result fspec_parse_disk(file_spec* spec, char_range text)
{
    return fspec_parse_any(spec, text, true);
}


// Description of a problem found by fspec_parse()
RT_STATIC const char* fspec_problem(fspec_result result)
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


