#include <compiler/codegen.h>
#include <compiler/compile.h>
#include <analysis.h>
#include <ast.h>
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>


// Load and analyse a program
void compile_load(const char* name)
{
    file_spec spec;
    fspec_result result = fspec_parse(&spec, range_z(name));
    if (result != fspec_ok) {
        msg_error("$Z: $Z", name, fspec_problem(result));
    }
    if (!parse_prog(&spec, range_z(""), NULL)) {
        msg_error("Program not found: $Z", name);
    }
    resolve_lines(ast.current);
    collect_data(ast.current);
    resolve_variables(ast.current, true);
    build_cfg(ast.current);
    analysis_check_prog(ast.current);
    warn_gosubs(ast.current);
}


// The default name of what is made from the program
void compile_default_name(char_buffer* out, const char* suffix)
{
    path_parts parts;
    path_split(&parts, ast_prog_file(ast.current));
    cbuf_clear(out);
    cbuf_putr(out, path_basename(&parts));
    cbuf_putz(out, suffix);
}


void compile_temp_names(char_buffer* dir, char_buffer* exe_path, bool save_temps)
{
    cbuf_clear(dir);
    if (save_temps) {
        compile_default_name(exe_path, ".tmp" PROGRAM_EXT);
        return;
    }
    io_make_temp_dir(dir, "c64basic-");
    char_buffer name;
    cbuf_init(&name, 0);
    compile_default_name(&name, PROGRAM_EXT);
    cbuf_clear(exe_path);
    cbuf_putz(exe_path, cbuf_getz(dir));
    cbuf_putz(exe_path, cbuf_getz(&name));
    cbuf_free(&name);
}


void compile_remove_temp(const char* dir, const char* exe_path, bool save_temps)
{
    if (save_temps) {
        return;
    }
    io_remove(exe_path);
    if (*dir) {
        io_remove_dir(dir);
    }
}


// The name of the C program for a program
void compile_c_name(char_buffer* out, const char* exe_path)
{
    size_t len = strlen(exe_path);
    size_t ext = strlen(PROGRAM_EXT);
    if (ext > 0 && len > ext && iequals_zz(exe_path + len - ext, PROGRAM_EXT)) {
        len -= ext;
    }
    cbuf_clear(out);
    cbuf_putn(out, exe_path, len);
    cbuf_putz(out, ".c");
}


void compile_default_options(compile_options* options)
{
    options->cc = NULL;
    options->debug = false;
    options->save_temps = false;
    for (size_t i = 0; i < elements(options->disks); ++i) {
        options->disks[i] = NULL;
    }
    options->args = "AR";
    options->args_given = false;
}


void compile_args_option(compile_options* options, const char* arg)
{
    if (!arg) {
        arg = "AR";
    }
    if (!parse_is_name(arg)) {
        msg_error("--args=$Z: give the name of a variable, such as AR", arg);
    }
    options->args = arg;
    options->args_given = true;
}


void compile_disk_option(compile_options* options, const char* arg)
{
    char_range text = range_z(arg);
    size_t i = 0;
    unsigned device = 0;
    while (i < text.len && is_digit(text.str[i]) && device < 100) {
        device = device * 10 + (unsigned)(text.str[i++] - '0');
    }
    if (i == 0 || i >= text.len || text.str[i] != ':' || i + 1 == text.len) {
        msg_error("--disk $Z: give DEVICE:PATH, such as 8:.", arg);
    }
    if (device < 8 || device > 15) {
        msg_error("--disk $Z: the device must be 8 to 15", arg);
    }
    const char* path = arg + i + 1;
    path_parts parts;
    path_split(&parts, path);
    if (iequals_rz(path_extension(&parts), ".d64")) {
        msg_error("--disk $Z: .d64 images are not supported yet", arg);
    }
    options->disks[device - 8] = path;
}


// Write the C program
// PERF: the prelude holds the ROM images, about 94 KB of the C program as
//       hex, though only machine code started by SYS and PEEK of the ROM
//       areas need them. Everything is static, so the C compiler leaves out
//       what is not used, and the program is not larger for them, but they
//       cost time to compile. A prelude without them could be used for a
//       program without SYS and PEEK, which the compiler can see
void compile_write_c(const char* c_path, const compile_options* options)
{
    char_range prelude = compiler_prelude();
    size_t lines = 1;
    for (size_t i = 0; i < prelude.len; ++i) {
        lines += prelude.str[i] == '\n';
    }
    codegen_options codegen;
    codegen.c_file = c_path;
    codegen.first_line = lines;
    // A program loaded from an original .prg file has no text to refer to
    const char* bas_file = ast_prog_file(ast.current);
    path_parts parts;
    path_split(&parts, bas_file);
    bool prg = iequals_rz(path_extension(&parts), ".prg");
    codegen.bas_file = options->debug && !prg ? bas_file : NULL;
    codegen.disks = options->disks;
    codegen.debug = options->debug;
    codegen.args = options->args;
    codegen.args_given = options->args_given;

    char_buffer code;
    cbuf_init(&code, 0);
    generate_c(&code, ast.current, &codegen);
    io_file file;
    io_open(&file, c_path, io_write_bin);
    io_write(&file, prelude.str, prelude.len);
    char_range text = cbuf_getr(&code);
    io_write(&file, text.str, text.len);
    io_close(&file);
    cbuf_free(&code);
}


// Whether the C compiler 'cc' takes the options of Microsoft's compiler: its
// name, without directory and extension, is cl or clang-cl
static bool is_msc(const char* cc)
{
    path_parts parts;
    path_split(&parts, cc);
    char_range name = path_basename(&parts);
    return iequals_rz(name, "cl") || iequals_rz(name, "clang-cl");
}


// Compile the C program
void compile_c(const char* c_path, const char* exe_path, const compile_options* options)
{
    const char* cc = options->cc ? options->cc : DEFAULT_CC;
    char_buffer fe;
    cbuf_init(&fe, 0);
    const char* argv[8];
    size_t argc = 0;
    argv[argc++] = cc;
    if (is_msc(cc)) {
        cbuf_putz(&fe, "-Fe:");
        cbuf_putz(&fe, exe_path);
        argv[argc++] = "-nologo";
        argv[argc++] = options->debug ? "-Zi" : "-O2";
        argv[argc++] = cbuf_getz(&fe);
        argv[argc++] = c_path;
    } else {
        argv[argc++] = options->debug ? "-g" : "-O2";
        argv[argc++] = "-o";
        argv[argc++] = exe_path;
        argv[argc++] = c_path;
        argv[argc++] = "-lm";
    }
    argv[argc] = NULL;

    int status = process_run(argv);
    cbuf_free(&fe);
    if (status != 0) {
        msg_error("The C compiler $Z failed; the C program is kept in $Z", cc, c_path);
    }
    if (!options->save_temps) {
        io_remove(c_path);
    }
}
