#ifndef RUNTIME_FSYS_H
#define RUNTIME_FSYS_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "chars.h"
#include "util.h"


// Detect file system of host
#ifdef _WIN32
    #define FSYS_MICROSOFT
    #define FSYS_PREFIXED(name) ms_ ## name
#else
    #define FSYS_PREFIXED(name) posix_ ## name
#endif


// Pathname components
typedef struct {
    const char* dir;
    const char* base;
    const char* ext;
    const char* end;
} path_parts;


// Microsoft-family (DOS, OS/2 and Windows)
RT_EXTERN const char* ms_filename_begin(const char* path);
RT_EXTERN const char* ms_filename_end(const char* begin);
RT_EXTERN void ms_path_split(path_parts* parts, const char* path);
RT_EXTERN char_range ms_program_name(const char* path);


// POSIX-family (Linux, UNIX, Solaris, AIX...)
RT_EXTERN const char* posix_filename_begin(const char* path);
RT_EXTERN const char* posix_filename_end(const char* begin);
RT_EXTERN void posix_path_split(path_parts* parts, const char* path);
RT_EXTERN char_range posix_program_name(const char* path);


// The ones we use on host platform
#define filename_begin(path) FSYS_PREFIXED(filename_begin)(path)
#define filename_end(begin) FSYS_PREFIXED(filename_end)(begin)
#define path_split(parts, path) FSYS_PREFIXED(path_split)(parts, path)
#define program_name(path) FSYS_PREFIXED(program_name)(path)


// Get components of a split pathname
RT_EXTERN char_range path_directory(const path_parts* parts);
RT_EXTERN char_range path_filename(const path_parts* parts);
RT_EXTERN char_range path_basename(const path_parts* parts);
RT_EXTERN char_range path_extension(const path_parts* parts);


#endif // RUNTIME_FSYS_H
