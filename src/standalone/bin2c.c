// bin2c - embed binary files in C source as constant byte arrays
//
// Usage: bin2c [-C <cfile>] [-H <hfile>] [-e <macro>] [-d <macro>] [--]
//              <input>...
//        bin2c --help
//
// An <input> is <symbol>=<file>, or <symbol>[<size>]=<file> with brackets, for
// a file that must have exactly that size.
//
// Every input becomes an array <symbol>_data, a macro <symbol>_size and a
// bin2c_image <symbol>. Declarations go to the header, definitions to the C
// file, and either goes to standard output when its option is left out.
//
// -e and -d name macros that control linkage, such as when the generated code
// is to be static in a program compiled as one file: the declarations start
// with the -e macro instead of 'extern', and the definitions with the -d
// macro. Unless defined already, the outputs define them as 'extern' and as
// nothing, so the defaults give the usual external linkage.
// Nothing is written until every input has been read and checked, and on an
// error every output file created so far is removed again.

#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


// Limits on the size of an input file
#define KILO           ((size_t)1024)
#define MAX_SIZE       (4 * KILO * KILO)
#define BYTES_PER_LINE 8


// One input file, its symbol and its contents
typedef struct {
    char*          symbol;
    const char*    path;
    bool           has_expected_size;
    size_t         expected_size;
    unsigned char* data;
    size_t         size;
} input;


// One output file, or standard output when path is NULL
typedef struct {
    const char* path;
    FILE*       fp;
    bool        created;
} output;


// Inputs and outputs, in command line order
static input* inputs      = NULL;
static size_t input_count = 0;
static output c_output    = { NULL, NULL, false };
static output h_output    = { NULL, NULL, false };
static const char* extern_macro = NULL;    // -e
static const char* define_macro = NULL;    // -d


// Name of an output for messages
static const char* output_name(const output* out)
{
    return out->path ? out->path : "standard output";
}


// Close an output file, if open, and remove it, if created by this program
static void discard_output(output* out)
{
    if (out->fp && out->fp != stdout) {
        fclose(out->fp);
    }
    out->fp = NULL;
    if (out->created) {
        remove(out->path);
        out->created = false;
    }
}


// Report an error, with the reason for error if nonzero, clean up and exit
static void fail(int error, const char* format, ...)
{
    fputs("bin2c: ", stderr);
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    if (error) {
        fprintf(stderr, ": %s", strerror(error));
    }
    fputc('\n', stderr);
    discard_output(&c_output);
    discard_output(&h_output);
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


// True if the strings are equal
static bool equals(const char* str1, const char* str2)
{
    return strcmp(str1, str2) == 0;
}


// Character classes, independent of locale
static bool is_digit(char ch)
{
    return ch >= '0' && ch <= '9';
}


static bool is_letter(char ch)
{
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_';
}


// Length of the C identifier at the start of str, or 0 if there is none
static size_t identifier_length(const char* str)
{
    if (!is_letter(str[0])) {
        return 0;
    }
    size_t len = 1;
    while (is_letter(str[len]) || is_digit(str[len])) {
        ++len;
    }
    return len;
}


// Report a malformed input argument
static void bad_input(const char* arg)
{
    fail(0, "Bad argument: %s", arg);
}


// Parse <digits>[K|M] at pos into size, and return the position after it
static const char* parse_size(const char* arg, const char* pos, size_t* size)
{
    if (!is_digit(*pos)) {
        bad_input(arg);
    }
    size_t value = 0;
    while (is_digit(*pos)) {
        value = value * 10 + (size_t)(*pos - '0');
        if (value > MAX_SIZE) {
            fail(0, "Size too big: %s", arg);
        }
        ++pos;
    }
    size_t unit = 1;
    if (*pos == 'K') {
        unit = KILO;
        ++pos;
    } else if (*pos == 'M') {
        unit = KILO * KILO;
        ++pos;
    }
    if (value > MAX_SIZE / unit) {
        fail(0, "Size too big: %s", arg);
    }
    *size = value * unit;
    return pos;
}


// Parse <symbol>[[<size>]]=<file> into in
static void parse_input(input* in, const char* arg)
{
    size_t len = identifier_length(arg);
    if (len == 0) {
        bad_input(arg);
    }
    const char* pos = arg + len;

    in->has_expected_size = false;
    in->expected_size     = 0;
    if (*pos == '[') {
        pos = parse_size(arg, pos + 1, &in->expected_size);
        if (*pos != ']') {
            bad_input(arg);
        }
        in->has_expected_size = true;
        ++pos;
    }
    if (pos[0] != '=' || pos[1] == '\0') {
        bad_input(arg);
    }

    in->symbol = (char*)reallocate(NULL, len + 1);
    memcpy(in->symbol, arg, len);
    in->symbol[len] = '\0';
    in->path = pos + 1;
    in->data = NULL;
    in->size = 0;
}


// Write the help and exit
static void help(void)
{
    fputs(
        "Usage: bin2c [OPTION...] [--] INPUT...\n"
        "Embed binary files in C source as constant byte arrays.\n"
        "\n"
        "An INPUT is SYMBOL=FILE, or SYMBOL[SIZE]=FILE with the brackets, for a FILE\n"
        "that must have exactly that size, in bytes or with K or M, as in\n"
        "'basic_rom[8K]=basic.rom'. A FILE can be up to 4M.\n"
        "\n"
        "Every FILE becomes an array SYMBOL_data of unsigned char, a macro SYMBOL_size\n"
        "with its size, and a bin2c_image SYMBOL with both. Declarations go to the\n"
        "header and definitions to the C file, which does not include the header;\n"
        "either goes to standard output when its option is left out. Nothing is\n"
        "written until every FILE has been read, and on an error the files created\n"
        "are removed again.\n"
        "\n"
        "Options:\n"
        "  -C CFILE                    C file to create, with the definitions\n"
        "  -H HFILE                    Header to create, with the declarations\n"
        "  -e MACRO                    Macro to write instead of 'extern' in declarations\n"
        "  -d MACRO                    Macro to write in front of definitions\n"
        "  --help                      Write this help and stop\n"
        "\n"
        "-e and -d are for linkage other than the usual, as when the generated code\n"
        "is to be static in a program compiled as one file. Unless defined already,\n"
        "the outputs define them as 'extern' and as nothing.\n"
        "\n"
        "Example:\n"
        "  bin2c -C roms.c -H roms.h 'basic_rom[8K]=basic.rom'\n",
        stdout);
    exit(EXIT_SUCCESS);
}


// Parse options and inputs
static void parse_command_line(int argc, char* argv[])
{
    int i = 1;
    for (; i < argc && argv[i][0] == '-'; ++i) {
        const char* opt = argv[i];
        if (equals(opt, "--")) {
            ++i;
            break;
        }
        if (equals(opt, "--help")) {
            help();
        }
        if (equals(opt, "-e") || equals(opt, "-d")) {
            const char** macro = equals(opt, "-e") ? &extern_macro : &define_macro;
            if (*macro) {
                fail(0, "Option used more than once: %s", opt);
            }
            if (++i == argc) {
                fail(0, "Missing macro name after %s", opt);
            }
            if (identifier_length(argv[i]) != strlen(argv[i])) {
                fail(0, "Bad macro name after %s: %s", opt, argv[i]);
            }
            *macro = argv[i];
            continue;
        }
        output* out = NULL;
        if (equals(opt, "-C")) {
            out = &c_output;
        } else if (equals(opt, "-H")) {
            out = &h_output;
        } else {
            fail(0, "Bad option: %s (see bin2c --help)", opt);
        }
        if (out->path) {
            fail(0, "Option used more than once: %s", opt);
        }
        if (++i == argc) {
            fail(0, "Missing filename after %s", opt);
        }
        out->path = argv[i];
    }
    if (c_output.path && h_output.path && equals(c_output.path, h_output.path)) {
        fail(0, "Same file for -C and -H: %s", c_output.path);
    }
    if (i == argc) {
        fail(0, "No input files (see bin2c --help)");
    }

    inputs = (input*)reallocate(NULL, (size_t)(argc - i) * sizeof(input));
    for (; i < argc; ++i) {
        parse_input(&inputs[input_count++], argv[i]);
    }
}


// Fail if two inputs have the same symbol
static void check_symbols(void)
{
    for (size_t i = 0; i < input_count; ++i) {
        for (size_t j = 0; j < i; ++j) {
            if (equals(inputs[i].symbol, inputs[j].symbol)) {
                fail(0, "Symbol used more than once: %s", inputs[i].symbol);
            }
        }
    }
}


// Read a whole input file, without relying on its size being known up front
static void load(input* in)
{
    errno = 0;
    FILE* fp = fopen(in->path, "rb");
    if (fp == NULL) {
        fail(errno, "Error opening \"%s\"", in->path);
    }

    size_t capacity = 0;
    for (;;) {
        if (in->size == capacity) {
            capacity = capacity ? 2 * capacity : 4 * KILO;
            if (capacity > MAX_SIZE + 1) {
                capacity = MAX_SIZE + 1;
            }
            in->data = (unsigned char*)reallocate(in->data, capacity);
        }
        size_t wanted = capacity - in->size;
        size_t got = fread(in->data + in->size, 1, wanted, fp);
        in->size += got;
        if (got < wanted || in->size > MAX_SIZE) {
            break;
        }
    }

    int error = errno;
    bool failed = ferror(fp) != 0;
    fclose(fp);
    if (failed) {
        fail(error, "Error reading \"%s\"", in->path);
    }
    if (in->size > MAX_SIZE) {
        fail(0, "Error loading \"%s\": File too big", in->path);
    }
    if (in->has_expected_size && in->size != in->expected_size) {
        fail(0, "Error loading \"%s\": Size mismatch (%zu/%zu)",
             in->path, in->size, in->expected_size);
    }
}


// Open an output file, or use standard output
static void open_output(output* out)
{
    if (out->path == NULL) {
        out->fp = stdout;
        return;
    }
    errno = 0;
    out->fp = fopen(out->path, "w");
    if (out->fp == NULL) {
        fail(errno, "Error creating \"%s\"", out->path);
    }
    out->created = true;
}


// Flush and close an output, and fail if anything written to it was lost
static void close_output(output* out)
{
    FILE* fp = out->fp;
    out->fp = NULL;

    errno = 0;
    bool ok = fflush(fp) == 0 && ferror(fp) == 0;
    int error = errno;
    if (fp != stdout && fclose(fp) != 0 && ok) {
        ok = false;
        error = errno;
    }
    if (!ok) {
        fail(error, "Error writing \"%s\"", output_name(out));
    }
}


// The type shared by all images; guarded, as both outputs may define it
static void write_type(FILE* fp)
{
    fputs(
        "#ifndef GOT_BIN2C_IMAGE\n"
        "#define GOT_BIN2C_IMAGE\n"
        "    typedef struct {\n"
        "        unsigned    size;\n"
        "        const void* data;\n"
        "    } bin2c_image;\n"
        "#endif\n"
        "\n",
        fp
    );
}


// Default definitions of the linkage macros
static void write_macros(FILE* fp)
{
    if (extern_macro) {
        fprintf(fp, "#ifndef %s\n    #define %s extern\n#endif\n", extern_macro, extern_macro);
    }
    if (define_macro) {
        fprintf(fp, "#ifndef %s\n    #define %s\n#endif\n", define_macro, define_macro);
    }
    if (extern_macro || define_macro) {
        fputc('\n', fp);
    }
}


// What declarations start with, and what definitions start with (followed by
// a space unless empty)
static const char* declaration_prefix(void)
{
    return extern_macro ? extern_macro : "extern";
}


static const char* definition_prefix(void)
{
    return define_macro ? define_macro : "";
}


// Extra array element for an empty input, as C does not allow empty arrays
static const char* padding(const input* in)
{
    return in->size ? "" : "+1";
}


// Declarations of one input, for both the header and the C file
static void write_declarations(FILE* fp, const input* in)
{
    fprintf(fp, "#define %s_size %zuu\n\n", in->symbol, in->size);
    fprintf(fp, "%s const unsigned char %s_data[%s_size%s];\n",
            declaration_prefix(), in->symbol, in->symbol, padding(in));
    fprintf(fp, "%s const bin2c_image %s;\n\n", declaration_prefix(), in->symbol);
}


// Definitions of one input, for the C file
static void write_definitions(FILE* fp, const input* in)
{
    fprintf(fp, "%s%sunsigned const char %s_data[%s_size%s] = {\n",
            definition_prefix(), define_macro ? " " : "", in->symbol, in->symbol,
            padding(in));
    if (in->size == 0) {
        fputs("    0\n", fp);
    }
    for (size_t i = 0; i < in->size; ++i) {
        if (i % BYTES_PER_LINE == 0) {
            fputs("   ", fp);
        }
        fprintf(fp, " 0x%02Xu,", (unsigned)in->data[i]);
        if (i % BYTES_PER_LINE == BYTES_PER_LINE - 1 || i + 1 == in->size) {
            fputc('\n', fp);
        }
    }
    fputs("};\n\n", fp);
    fprintf(fp, "%s%sconst bin2c_image %s = {\n",
            definition_prefix(), define_macro ? " " : "", in->symbol);
    fprintf(fp, "    %zu,\n", in->size);
    fprintf(fp, "    %s_data,\n", in->symbol);
    fputs("};\n\n", fp);
}


int main(int argc, char* argv[])
{
    parse_command_line(argc, argv);
    check_symbols();
    for (size_t i = 0; i < input_count; ++i) {
        load(&inputs[i]);
    }

    open_output(&c_output);
    open_output(&h_output);

    if (h_output.fp != c_output.fp) {
        write_macros(h_output.fp);
        write_type(h_output.fp);
    }
    write_macros(c_output.fp);
    write_type(c_output.fp);
    for (size_t i = 0; i < input_count; ++i) {
        write_declarations(h_output.fp, &inputs[i]);
        write_declarations(c_output.fp, &inputs[i]);
        write_definitions(c_output.fp, &inputs[i]);
    }

    close_output(&c_output);
    close_output(&h_output);
    return EXIT_SUCCESS;
}
