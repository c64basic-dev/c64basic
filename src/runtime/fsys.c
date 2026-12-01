#include <runtime/char.h>
#include <runtime/chars.h>
#include <runtime/fsys.h>
#include <runtime/util.h>
#include <stdbool.h>
#include <string.h>


//=============================================================================
//  Common
//=============================================================================

// Test if 'begin' to 'end' holds nothing but dots, such as "." or ".."
static bool only_dots(const char* begin, const char* end)
{
    while (begin < end) {
        if (*begin++ != '.') {
            return false;
        }
    }
    return true;
}


// Fill in 'parts' given the filename from 'base' to 'end' within 'path'. The
// extension starts at the last dot, but a leading dot does not start one
// (".bashrc"), and a name of only dots has none
static void split_filename(path_parts* parts, const char* path,
                           const char* base, const char* end)
{
    parts->dir  = path;
    parts->base = base;
    parts->ext  = end;
    parts->end  = end;

    if (only_dots(base, end)) {
        return;
    }
    const char* pos = end;
    while (pos > base + 1) {
        if (*--pos == '.') {
            parts->ext = pos;
            return;
        }
    }
}


// Get leading directory
RT_STATIC char_range path_directory(const path_parts* parts)
{
    return range_begin_end(parts->dir, parts->base);
}


// Get filename with extension
RT_STATIC char_range path_filename(const path_parts* parts)
{
    return range_begin_end(parts->base, parts->end);
}


// Get filename without extension
RT_STATIC char_range path_basename(const path_parts* parts)
{
    return range_begin_end(parts->base, parts->ext);
}


// Get extension
RT_STATIC char_range path_extension(const path_parts* parts)
{
    return range_begin_end(parts->ext, parts->end);
}


//=============================================================================
//  Microsoft, including Windows
//=============================================================================

// Directory separator?
static inline bool ms_is_dirsep(char ch)
{
    return ch == '\\' || ch == '/';
}


// Valid in filename (and not separator): not a control character and none
// of the characters reserved by Windows, < > : " / \ | ? *
static inline bool ms_is_name(char ch)
{
    return (unsigned char)ch >= ' ' && strchr("<>:\"/\\|?*", ch) == NULL;
}


// Does 'path' begin with drive letter?
static inline bool ms_is_drive(const char* path)
{
    return is_alpha(path[0]) && path[1] == ':';
}


// Skip leading directory separators
static const char* ms_skip_dirsep(const char* path)
{
    while (ms_is_dirsep(*path)) {
        ++path;
    }
    return path;
}


// Skip valid name, not including separators
static const char* ms_skip_name(const char* path)
{
    while (ms_is_name(*path)) {
        ++path;
    }
    return path;
}


// Does 'path' begin with two directory separators (UNC or device path)?
static inline bool ms_is_double_dirsep(const char* path)
{
    return ms_is_dirsep(path[0]) && ms_is_dirsep(path[1]);
}


// Does 'path' begin with the DOS device path prefix \\.\ or \\?\ ?
static inline bool ms_is_device(const char* path)
{
    return ms_is_double_dirsep(path)
        && (path[2] == '.' || path[2] == '?')
        && ms_is_dirsep(path[3]);
}


// Does 'path' begin with "UNC\", the UNC link of a DOS device path?
static inline bool ms_is_unc_link(const char* path)
{
    return to_lower(path[0]) == 'u'
        && to_lower(path[1]) == 'n'
        && to_lower(path[2]) == 'c'
        && ms_is_dirsep(path[3]);
}


// Skip "server\share\" of a UNC path, the leading separators already skipped
static const char* ms_skip_server_share(const char* path)
{
    if (ms_is_name(*path)) {
        path = ms_skip_dirsep(ms_skip_name(path));
        if (ms_is_name(*path)) {
            path = ms_skip_dirsep(ms_skip_name(path));
        }
    }
    return path;
}


// Skip the volume or device of a DOS device path, such as "C:",
// "Volume{...}" or "COM1", the prefix already skipped
static const char* ms_skip_volume(const char* path)
{
    while (*path && !ms_is_dirsep(*path)) {
        ++path;
    }
    return ms_skip_dirsep(path);
}


// Skip to relative path: past a drive, "\\server\share\", or a DOS device
// path prefix with its volume or "UNC\server\share\". A \\?\ path is not
// normalized by Windows, so in fact trailing dots and spaces are part of its
// name, and '/' is not a separator. We do not model that
static const char* ms_skip_root(const char* path)
{
    if (ms_is_device(path)) {
        path += 4;
        return ms_is_unc_link(path)
            ? ms_skip_server_share(path + 4)
            : ms_skip_volume(path);
    }
    if (ms_is_drive(path)) {
        return path + 2;
    }
    if (ms_is_double_dirsep(path)) {
        return ms_skip_server_share(path + 2);
    }
    return path;
}


// Locate basename within 'path'
RT_STATIC const char* ms_filename_begin(const char* path)
{
    path = ms_skip_root(path);
    const char* base = path;
    while (*path) {
        if (ms_is_dirsep(*path)) {
            base = ++path;
        } else if (ms_is_name(*path)) {
            ++path;
        } else {
            return path + strlen(path);
        }
    }
    return base;
}


// Locate end of filename. 'begin' must be result of ms_filename_begin()
RT_STATIC const char* ms_filename_end(const char* begin)
{
    const char* end = begin;
    while (ms_is_name(*end)) {
        ++end;
    }
    while (end > begin && (end[-1] == '.' || end[-1] == ' ')) {
        --end;
    }
    return end;
}


// Split pathname into its components
RT_STATIC void ms_path_split(path_parts* parts, const char* path)
{
    const char* base = ms_filename_begin(path);
    split_filename(parts, path, base, ms_filename_end(base));
}


// Get name of program (pathname without ".exe")
RT_STATIC char_range ms_program_name(const char* path)
{
    path_parts parts;
    ms_path_split(&parts, path);
    char_range ext = path_extension(&parts);
    return iequals_rz(ext, ".exe")
        ? range_begin_end(parts.dir, parts.ext)
        : range_begin_end(parts.dir, parts.end);
}


//=============================================================================
//  POSIX, including Linux
//=============================================================================

// Locate basename within 'path'
RT_STATIC const char* posix_filename_begin(const char* path)
{
    const char* sep = strrchr(path, '/');
    return sep ? sep + 1 : path;
}


// Locate end of filename. 'begin' must be result of posix_filename_begin()
RT_STATIC const char* posix_filename_end(const char* begin)
{
    return begin + strlen(begin);
}


// Split pathname into its components
RT_STATIC void posix_path_split(path_parts* parts, const char* path)
{
    const char* base = posix_filename_begin(path);
    split_filename(parts, path, base, posix_filename_end(base));
}


// Get name of program (same as 'path')
RT_STATIC char_range posix_program_name(const char* path)
{
    return range_z(path);
}
