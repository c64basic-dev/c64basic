// amalgamate - join C sources and the headers they include into one file
//
// Usage: amalgamate [-o <file>] [-I <dir>]... [-D <name>[=<value>]]...
//                   [-l] [-m] [--] <file>...
//        amalgamate --help
//
// The input files are copied to the output in command line order. An
// #include that names a file found relative to the including file (for
// "...") or in one of the -I directories is replaced by that file the first
// time, and by a comment after that, as if every header had #pragma once.
// Any other #include, such as of a standard header, is kept where it is. A
// header therefore comes before the first code that uses it, in the order the
// compiler sees it when the sources are compiled one by one.
//
// The tool does not parse C, only enough to find comments, string literals
// and preprocessor directives. An #include of a file of the project inside a
// conditional block is an error, as it could not be left out the second time;
// the include guard around a whole header does not count.
//
// -l writes #line directives, so messages from the compiler refer to the
// original files. -m checks macros defined in the input files themselves
// (not in their headers): a source sees only its own macros when compiled
// alone, but here they reach everything after it, so the name of such a
// macro must not appear anywhere later, unless the source #undef's it.
//
// A feature test macro, such as _POSIX_C_SOURCE, only works if it is defined
// before the first standard header. Defining one after a header that is not
// part of the project has been written is therefore an error: it must come
// first, from -D or at the top of the first input file.
//
// On an error, the output file is removed again.

#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


// Growing array of characters, always null-terminated
typedef struct {
    char*  str;
    size_t len;
    size_t capacity;
} buffer;


// One -D option
typedef struct {
    const char* name;
    const char* value;
} definition;


// A macro checked by -m
typedef struct {
    const char* name;
    const char* path;       // Where it was defined
    size_t      lineno;
    bool        active;     // Its file has ended, so later text must not use it
    bool        defined;    // Not #undef'ed
} macro;


// A file being copied
typedef struct {
    const char* path;
    char*       data;       // Whole file, lines terminated by '\0'
    char**      lines;
    size_t      line_count;
    bool        top_level;  // Named on the command line, not included
    bool        in_comment; // Inside a block comment at the current line
    size_t      depth;      // Nesting of #if and friends
    size_t      guard;      // Depth of the include guard, if any
    bool        closed;     // The #endif of the include guard has been seen
    size_t      guarded;    // Line of the first #include inside the guard
} source;


// Options and state
static const char*  output_path    = NULL;
static FILE*        output         = NULL;
static bool         output_created = false;
static const char** include_dirs   = NULL;
static size_t       include_count  = 0;
static definition*  definitions    = NULL;
static size_t       define_count   = 0;
static bool         write_lines    = false;
static bool         check_macros   = false;
static char**       done           = NULL;  // Paths already copied
static size_t       done_count     = 0;
static size_t       done_capacity  = 0;
static macro*       macros         = NULL;
static size_t       macro_count    = 0;
static size_t       macro_capacity = 0;
static size_t       conflicts      = 0;
static bool         external_seen  = false; // An #include was kept


// Macros that select what the system headers declare
static const char* const feature_macros[] = {
    "_POSIX_C_SOURCE", "_POSIX_SOURCE", "_XOPEN_SOURCE",
    "_XOPEN_SOURCE_EXTENDED", "_GNU_SOURCE", "_DEFAULT_SOURCE", "_BSD_SOURCE",
    "_SVID_SOURCE", "_ISOC99_SOURCE", "_ISOC11_SOURCE", "_LARGEFILE_SOURCE",
    "_LARGEFILE64_SOURCE", "_FILE_OFFSET_BITS", "_TIME_BITS", "_REENTRANT",
    "_THREAD_SAFE", "_DARWIN_C_SOURCE", "_NETBSD_SOURCE", "_ALL_SOURCE",
    "__EXTENSIONS__", "__STDC_WANT_LIB_EXT1__", "__STDC_FORMAT_MACROS",
    "__STDC_LIMIT_MACROS", "__STDC_CONSTANT_MACROS", "_USE_MATH_DEFINES",
    "_CRT_SECURE_NO_WARNINGS", "_WIN32_WINNT", "WINVER", "WIN32_LEAN_AND_MEAN",
    "NOMINMAX",
};


// Close and remove the output, if created by this program
static void discard_output(void)
{
    if (output && output != stdout) {
        fclose(output);
    }
    output = NULL;
    if (output_created) {
        remove(output_path);
        output_created = false;
    }
}


// Report an error, with the reason for error if nonzero, clean up and exit
static void fail(int error, const char* format, ...)
{
    fputs("amalgamate: ", stderr);
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    if (error) {
        fprintf(stderr, ": %s", strerror(error));
    }
    fputc('\n', stderr);
    discard_output();
    exit(EXIT_FAILURE);
}


// Report an error at a line of a file
static void fail_at(const source* src, size_t lineno, const char* format, ...)
{
    fprintf(stderr, "%s:%zu: ", src->path, lineno);
    fputs("amalgamate: ", stderr);
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
    discard_output();
    exit(EXIT_FAILURE);
}


// Like realloc(), but fails instead of returning NULL
static void* reallocate(void* ptr, size_t size)
{
    void* result = realloc(ptr, size ? size : 1);
    if (result == NULL) {
        fail(0, "Out of memory");
    }
    return result;
}


// Make room for 'count' elements of 'size' bytes in an array
static void* grow(void* array, size_t* capacity, size_t count, size_t size)
{
    if (count < *capacity) {
        return array;
    }
    *capacity = *capacity ? 2 * *capacity : 16;
    return reallocate(array, *capacity * size);
}


// Copy of a string, or of its first 'len' characters
static char* copy_n(const char* str, size_t len)
{
    char* result = (char*)reallocate(NULL, len + 1);
    memcpy(result, str, len);
    result[len] = '\0';
    return result;
}


// True if the strings are equal
static bool equals(const char* str1, const char* str2)
{
    return strcmp(str1, str2) == 0;
}


// Append characters to a buffer
static void buf_putn(buffer* buf, const char* str, size_t len)
{
    if (buf->len + len + 1 > buf->capacity) {
        while (buf->len + len + 1 > buf->capacity) {
            buf->capacity = buf->capacity ? 2 * buf->capacity : 256;
        }
        buf->str = (char*)reallocate(buf->str, buf->capacity);
    }
    memcpy(buf->str + buf->len, str, len);
    buf->len += len;
    buf->str[buf->len] = '\0';
}


static void buf_putc(buffer* buf, char ch)
{
    buf_putn(buf, &ch, 1);
}


static void buf_clear(buffer* buf)
{
    buf_putn(buf, "", 0);
    buf->len = 0;
    buf->str[0] = '\0';
}


// Character classes, independent of locale
static bool is_space(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\f' || ch == '\v';
}


static bool is_digit(char ch)
{
    return ch >= '0' && ch <= '9';
}


static bool is_letter(char ch)
{
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_';
}


static bool is_separator(char ch)
{
    return ch == '/' || ch == '\\';
}


static const char* skip_space(const char* pos)
{
    while (is_space(*pos)) {
        ++pos;
    }
    return pos;
}


// Length of the identifier at pos, or 0 if there is none
static size_t identifier_length(const char* pos)
{
    if (!is_letter(*pos)) {
        return 0;
    }
    size_t len = 1;
    while (is_letter(pos[len]) || is_digit(pos[len])) {
        ++len;
    }
    return len;
}


// True if the identifier at pos is 'word'
static bool is_word(const char* pos, size_t len, const char* word)
{
    return len == strlen(word) && memcmp(pos, word, len) == 0;
}


// Path with "." and "dir/.." removed, so one file always gets the same path
static char* normalize(const char* path)
{
    size_t len = strlen(path);
    char* result = (char*)reallocate(NULL, len + 1);
    size_t out = 0;
    size_t kept = 0;    // Components in result that ".." may remove
    const char* pos = path;
    if (is_separator(*pos)) {
        result[out++] = *pos++;
    }
    while (*pos) {
        const char* end = pos;
        while (*end && !is_separator(*end)) {
            ++end;
        }
        size_t part = (size_t)(end - pos);
        if (part == 0 || (part == 1 && pos[0] == '.')) {
            // Skip empty and "." components
        } else if (part == 2 && pos[0] == '.' && pos[1] == '.' && kept > 0) {
            // Remove the last component and its separator
            out -= 1;
            while (out > 0 && !is_separator(result[out - 1])) {
                --out;
            }
            --kept;
        } else {
            memcpy(result + out, pos, part);
            out += part;
            result[out++] = '/';
            if (!(part == 2 && pos[0] == '.' && pos[1] == '.')) {
                ++kept;
            }
        }
        pos = *end ? end + 1 : end;
    }
    if (out > 1 && result[out - 1] == '/') {
        --out;
    }
    result[out] = '\0';
    return result;
}


// Directory part of a path, including the separator, or "" if none
static char* directory_of(const char* path)
{
    size_t len = strlen(path);
    while (len > 0 && !is_separator(path[len - 1])) {
        --len;
    }
    return copy_n(path, len);
}


// True if the file exists and can be read
static bool readable(const char* path)
{
    FILE* fp = fopen(path, "rb");
    if (fp == NULL) {
        return false;
    }
    fclose(fp);
    return true;
}


// Find an included file: "..." next to the including file first, then in the
// -I directories. Returns the normalized path, or NULL if not found
static char* find_include(const source* src, const char* name, bool quoted)
{
    buffer path = { NULL, 0, 0 };
    if (quoted) {
        char* dir = directory_of(src->path);
        buf_putn(&path, dir, strlen(dir));
        buf_putn(&path, name, strlen(name));
        free(dir);
        if (readable(path.str)) {
            char* result = normalize(path.str);
            free(path.str);
            return result;
        }
    }
    for (size_t i = 0; i < include_count; ++i) {
        buf_clear(&path);
        buf_putn(&path, include_dirs[i], strlen(include_dirs[i]));
        if (path.len > 0 && !is_separator(path.str[path.len - 1])) {
            buf_putc(&path, '/');
        }
        buf_putn(&path, name, strlen(name));
        if (readable(path.str)) {
            char* result = normalize(path.str);
            free(path.str);
            return result;
        }
    }
    free(path.str);
    return NULL;
}


// True if the file has been copied, or is being copied, already
static bool is_done(const char* path)
{
    for (size_t i = 0; i < done_count; ++i) {
        if (equals(done[i], path)) {
            return true;
        }
    }
    return false;
}


static void mark_done(const char* path)
{
    done = (char**)grow(done, &done_capacity, done_count, sizeof(char*));
    done[done_count++] = copy_n(path, strlen(path));
}


// Read a whole file and split it into lines; "\r\n" and "\n" end a line
static void load(source* src)
{
    errno = 0;
    FILE* fp = fopen(src->path, "rb");
    if (fp == NULL) {
        fail(errno, "Error opening \"%s\"", src->path);
    }
    buffer data = { NULL, 0, 0 };
    char chunk[4096];
    size_t got;
    while ((got = fread(chunk, 1, sizeof chunk, fp)) > 0) {
        buf_putn(&data, chunk, got);
    }
    int error = errno;
    bool failed = ferror(fp) != 0;
    fclose(fp);
    if (failed) {
        fail(error, "Error reading \"%s\"", src->path);
    }
    buf_putn(&data, "", 0);

    size_t capacity = 0;
    src->data = data.str;
    src->lines = NULL;
    src->line_count = 0;
    char* pos = data.str;
    char* end = data.str + data.len;
    while (pos < end) {
        char* eol = pos;
        while (eol < end && *eol != '\n') {
            ++eol;
        }
        src->lines = (char**)grow(src->lines, &capacity, src->line_count, sizeof(char*));
        src->lines[src->line_count++] = pos;
        char* next = eol < end ? eol + 1 : eol;
        if (eol > pos && eol[-1] == '\r') {
            --eol;
        }
        *eol = '\0';
        pos = next;
    }
}


// Copy a line to 'out' with comments replaced by a space, as the
// preprocessor does. String and character literals are copied unchanged
static void strip_comments(source* src, const char* line, buffer* out)
{
    buf_clear(out);
    const char* pos = line;
    while (*pos) {
        if (src->in_comment) {
            if (pos[0] == '*' && pos[1] == '/') {
                src->in_comment = false;
                buf_putc(out, ' ');
                pos += 2;
            } else {
                ++pos;
            }
        } else if (pos[0] == '/' && pos[1] == '*') {
            src->in_comment = true;
            pos += 2;
        } else if (pos[0] == '/' && pos[1] == '/') {
            buf_putc(out, ' ');
            break;
        } else if (*pos == '"' || *pos == '\'') {
            char quote = *pos;
            const char* start = pos++;
            while (*pos && *pos != quote) {
                pos += (pos[0] == '\\' && pos[1]) ? 2 : 1;
            }
            if (*pos) {
                ++pos;
            }
            buf_putn(out, start, (size_t)(pos - start));
        } else {
            buf_putc(out, *pos++);
        }
    }
}


// True if a line ends with a backslash, so the next line continues it
static bool continues(const char* line)
{
    size_t len = strlen(line);
    return len > 0 && line[len - 1] == '\\';
}


// Write a string to the output
static void put(const char* str)
{
    fputs(str, output);
}


// Write a #line directive, with the path as a string literal
static void put_line_directive(size_t lineno, const char* path)
{
    fprintf(output, "#line %zu \"", lineno);
    for (const char* pos = path; *pos; ++pos) {
        if (*pos == '\\' || *pos == '"') {
            fputc('\\', output);
        }
        fputc(*pos, output);
    }
    put("\"\n");
}


// The macro with the given name, or NULL
static macro* find_macro(const char* name, size_t len)
{
    for (size_t i = 0; i < macro_count; ++i) {
        if (strlen(macros[i].name) == len && memcmp(macros[i].name, name, len) == 0) {
            return &macros[i];
        }
    }
    return NULL;
}


// Remember a macro defined by an input file, for -m
static void define_macro(const source* src, size_t lineno, const char* name, size_t len)
{
    macro* mac = find_macro(name, len);
    if (mac && mac->active) {
        return;     // Defined by an earlier file: reported as a use
    }
    if (mac == NULL) {
        macros = (macro*)grow(macros, &macro_capacity, macro_count, sizeof(macro));
        mac = &macros[macro_count++];
        mac->name = copy_n(name, len);
        mac->active = false;
    }
    mac->path = src->path;
    mac->lineno = lineno;
    mac->defined = true;
}


// Forget a macro that its own file #undef's
static void undefine_macro(const source* src, const char* name, size_t len)
{
    macro* mac = find_macro(name, len);
    if (mac && !mac->active && equals(mac->path, src->path)) {
        mac->defined = false;
    }
}


// From the end of an input file, its macros must not be used any more
static void activate_macros(const source* src)
{
    for (size_t i = 0; i < macro_count; ++i) {
        if (equals(macros[i].path, src->path) && macros[i].defined) {
            macros[i].active = true;
        }
    }
}


// Report every name in a stripped line that is a macro of an earlier input
static void check_names(const source* src, size_t lineno, const char* text)
{
    const char* pos = text;
    while (*pos) {
        if (*pos == '"' || *pos == '\'') {
            char quote = *pos++;
            while (*pos && *pos != quote) {
                pos += (pos[0] == '\\' && pos[1]) ? 2 : 1;
            }
            if (*pos) {
                ++pos;
            }
        } else if (is_digit(*pos) || (pos[0] == '.' && is_digit(pos[1]))) {
            // A number, with suffixes and exponents such as 0x1Fu and 1e+5
            ++pos;
            while (is_digit(*pos) || is_letter(*pos) || *pos == '.'
                   || ((*pos == '+' || *pos == '-') && strchr("eEpP", pos[-1]))) {
                ++pos;
            }
        } else if (is_letter(*pos)) {
            size_t len = identifier_length(pos);
            macro* mac = find_macro(pos, len);
            if (mac && mac->active) {
                fprintf(stderr,
                        "%s:%zu: amalgamate: Macro %s from %s:%zu is used here\n",
                        src->path, lineno, mac->name, mac->path, mac->lineno);
                ++conflicts;
            }
            pos += len;
        } else {
            ++pos;
        }
    }
}


// Fail if a feature test macro is defined after a system header
static void check_feature_macro(const source* src, size_t lineno, const char* name, size_t len)
{
    if (!external_seen) {
        return;
    }
    for (size_t i = 0; i < sizeof feature_macros / sizeof feature_macros[0]; ++i) {
        if (is_word(name, len, feature_macros[i])) {
            fail_at(src, lineno, "%s must be defined before the first system "
                    "header: use -D or define it in the first file", feature_macros[i]);
        }
    }
}


static void copy_file(const char* path, bool top_level);


// Handle #include: copy the file the first time, otherwise keep or drop it.
// Returns false if the line is to be written unchanged
static bool include(source* src, size_t lineno, const char* pos)
{
    pos = skip_space(pos);
    char close;
    if (*pos == '"') {
        close = '"';
    } else if (*pos == '<') {
        close = '>';
    } else {
        return false;   // Computed #include: leave it to the preprocessor
    }
    const char* start = ++pos;
    while (*pos && *pos != close) {
        ++pos;
    }
    if (*pos != close) {
        fail_at(src, lineno, "Malformed #include");
    }
    char* name = copy_n(start, (size_t)(pos - start));
    char* path = find_include(src, name, close == '"');
    free(name);
    if (path == NULL) {
        external_seen = true;
        return false;
    }

    if (src->depth > src->guard) {
        fail_at(src, lineno, "#include of %s inside a conditional block", path);
    }
    if (src->guard && !src->guarded) {
        src->guarded = lineno;
    }
    put("// ");
    put(src->lines[lineno - 1]);
    put("\n");
    if (!is_done(path)) {
        copy_file(path, false);
        if (write_lines) {
            put_line_directive(lineno + 1, src->path);
        }
    }
    free(path);
    return true;
}


// Handle a directive. Returns false if the line is to be written unchanged
static bool directive(source* src, size_t lineno, const char* text, size_t* first)
{
    const char* pos = skip_space(text + 1);
    size_t len = identifier_length(pos);
    const char* arg = skip_space(pos + len);
    size_t arg_len = identifier_length(arg);
    ++*first;

    if (is_word(pos, len, "include")) {
        return include(src, lineno, pos + len);
    }
    if (is_word(pos, len, "define")) {
        check_feature_macro(src, lineno, arg, arg_len);
    }
    if (is_word(pos, len, "ifndef") || is_word(pos, len, "ifdef")
               || is_word(pos, len, "if")) {
        // An include guard is #ifndef NAME and #define NAME as first directives
        if (*first == 1 && is_word(pos, len, "ifndef")
            && lineno < src->line_count) {
            size_t next = lineno;
            while (next < src->line_count
                   && *skip_space(src->lines[next]) == '\0') {
                ++next;
            }
            if (next < src->line_count) {
                const char* def = skip_space(src->lines[next]);
                if (*def == '#') {
                    def = skip_space(def + 1);
                    size_t def_len = identifier_length(def);
                    const char* name = skip_space(def + def_len);
                    if (is_word(def, def_len, "define")
                        && identifier_length(name) == arg_len
                        && memcmp(name, arg, arg_len) == 0) {
                        src->guard = 1;
                    }
                }
            }
        }
        ++src->depth;
    } else if (is_word(pos, len, "endif")) {
        if (src->depth == 0) {
            fail_at(src, lineno, "#endif without #if");
        }
        --src->depth;
        if (src->depth < src->guard) {
            src->guard = 0;
            src->closed = true;
        }
    } else if (is_word(pos, len, "define") && src->top_level && check_macros) {
        if (arg_len) {
            define_macro(src, lineno, arg, arg_len);
        }
    } else if (is_word(pos, len, "undef") && src->top_level && check_macros) {
        undefine_macro(src, arg, arg_len);
    } else if (is_word(pos, len, "pragma") && is_word(arg, arg_len, "once")) {
        // Meaningless in one file, and compilers warn about it in the main file
        put("// ");
        put(src->lines[lineno - 1]);
        put("\n");
        return true;
    }
    return false;
}


// Copy a file to the output, with its includes handled
static void copy_file(const char* path, bool top_level)
{
    source src;
    src.path = path;
    src.top_level = top_level;
    src.in_comment = false;
    src.depth = 0;
    src.guard = 0;
    src.closed = false;
    src.guarded = 0;
    load(&src);
    mark_done(path);
    src.path = done[done_count - 1];    // Lives as long as the program

    if (write_lines) {
        put_line_directive(1, src.path);
    }
    buffer text = { NULL, 0, 0 };
    size_t first = 0;           // Directives seen, to find the include guard
    bool continued = false;     // Previous line ended with a backslash
    for (size_t i = 0; i < src.line_count; ++i) {
        const char* line = src.lines[i];
        bool was_in_comment = src.in_comment;
        strip_comments(&src, line, &text);
        // What looked like an include guard is not one if anything follows it
        if (src.closed && src.guarded && *skip_space(text.str) != '\0') {
            fail_at(&src, src.guarded, "#include inside a conditional block");
        }
        bool handled = false;
        bool is_include = false;
        if (!continued && !was_in_comment && *skip_space(text.str) == '#') {
            const char* pos = skip_space(skip_space(text.str) + 1);
            is_include = is_word(pos, identifier_length(pos), "include");
            handled = directive(&src, i + 1, skip_space(text.str), &first);
        }
        if (!handled) {
            put(line);
            put("\n");
        }
        if (!is_include && macro_count > 0) {
            check_names(&src, i + 1, text.str);
        }
        continued = continues(line);
    }
    if (src.depth != 0) {
        fail_at(&src, src.line_count, "#if without #endif");
    }
    if (src.in_comment) {
        fail_at(&src, src.line_count, "Unterminated comment");
    }
    if (top_level) {
        activate_macros(&src);
    }
    free(text.str);
    free(src.lines);
    free(src.data);
}


// Write the help and exit
static void help(void)
{
    fputs(
        "Usage: amalgamate [OPTION...] [--] FILE...\n"
        "Join C sources and the headers they include into one file.\n"
        "\n"
        "The files are copied in the order given. An #include of a file found\n"
        "relative to the including file (for \"...\") or in a directory given by -I is\n"
        "replaced by that file the first time, and by a comment after that, as if\n"
        "every header had #pragma once. Other #include lines, such as of standard\n"
        "headers, are kept where they are. C is not parsed, only enough to find\n"
        "comments, string literals and preprocessor directives.\n"
        "\n"
        "Options:\n"
        "  -o FILE                     File to create, instead of standard output\n"
        "  -I DIR                      Directory to search for included files\n"
        "  -D NAME[=VALUE]             Write #define NAME VALUE at the top\n"
        "  -l                          Write #line directives, so messages from the\n"
        "                              compiler refer to the original files\n"
        "  -m                          Fail if a macro defined in one of the FILEs is\n"
        "                              used after it, unless it is #undef'ed\n"
        "  --help                      Write this help and stop\n"
        "\n"
        "Errors: an #include of one of the files inside a conditional block (other\n"
        "than an include guard), as it could not be left out the second time; and a\n"
        "feature test macro, such as _POSIX_C_SOURCE, defined after a standard\n"
        "header, as it only works before the first one. On an error, the output file\n"
        "is removed again.\n"
        "\n"
        "Example:\n"
        "  amalgamate -o all.c -I include -l -m src/*.c\n",
        stdout);
    exit(EXIT_SUCCESS);
}


// Argument of an option, at argv[*i + 1]
static const char* option_argument(int argc, char* argv[], int* i)
{
    if (++*i == argc) {
        fail(0, "Missing argument after %s", argv[*i - 1]);
    }
    return argv[*i];
}


// Parse options; returns the index of the first input file
static int parse_command_line(int argc, char* argv[])
{
    include_dirs = (const char**)reallocate(NULL, (size_t)argc * sizeof(const char*));
    definitions = (definition*)reallocate(NULL, (size_t)argc * sizeof(definition));

    int i = 1;
    for (; i < argc && argv[i][0] == '-'; ++i) {
        const char* opt = argv[i];
        if (equals(opt, "--")) {
            ++i;
            break;
        } else if (equals(opt, "--help")) {
            help();
        } else if (equals(opt, "-o")) {
            if (output_path) {
                fail(0, "Option used more than once: %s", opt);
            }
            output_path = option_argument(argc, argv, &i);
        } else if (equals(opt, "-I")) {
            include_dirs[include_count++] = option_argument(argc, argv, &i);
        } else if (equals(opt, "-D")) {
            const char* arg = option_argument(argc, argv, &i);
            size_t len = identifier_length(arg);
            if (len == 0 || (arg[len] != '\0' && arg[len] != '=')) {
                fail(0, "Bad argument to -D: %s", arg);
            }
            definitions[define_count].name = copy_n(arg, len);
            definitions[define_count].value = arg[len] ? arg + len + 1 : "";
            ++define_count;
        } else if (equals(opt, "-l")) {
            write_lines = true;
        } else if (equals(opt, "-m")) {
            check_macros = true;
        } else {
            fail(0, "Bad option: %s (see amalgamate --help)", opt);
        }
    }
    if (i == argc) {
        fail(0, "No input files (see amalgamate --help)");
    }
    return i;
}


// Open the output file, or use standard output
static void open_output(void)
{
    if (output_path == NULL) {
        output = stdout;
        return;
    }
    errno = 0;
    output = fopen(output_path, "w");
    if (output == NULL) {
        fail(errno, "Error creating \"%s\"", output_path);
    }
    output_created = true;
}


// Flush and close the output, and fail if anything written to it was lost
static void close_output(void)
{
    FILE* fp = output;
    errno = 0;
    bool ok = fflush(fp) == 0 && ferror(fp) == 0;
    int error = errno;
    if (fp != stdout) {
        output = NULL;
        if (fclose(fp) != 0 && ok) {
            ok = false;
            error = errno;
        }
    }
    if (!ok) {
        fail(error, "Error writing \"%s\"",
             output_path ? output_path : "standard output");
    }
}


int main(int argc, char* argv[])
{
    int first = parse_command_line(argc, argv);
    open_output();
    put("// Generated by amalgamate. Do not edit\n\n");
    for (size_t i = 0; i < define_count; ++i) {
        fprintf(output, "#define %s%s%s\n", definitions[i].name,
                *definitions[i].value ? " " : "", definitions[i].value);
    }
    if (define_count > 0) {
        put("\n");
    }
    for (int i = first; i < argc; ++i) {
        char* path = normalize(argv[i]);
        if (!is_done(path)) {
            copy_file(path, true);
        }
        free(path);
    }
    if (conflicts > 0) {
        fail(0, "%zu use%s of macros from earlier files",
             conflicts, conflicts == 1 ? "" : "s");
    }
    close_output();
    return EXIT_SUCCESS;
}
