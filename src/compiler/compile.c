#include <compiler/codegen.h>
#include <compiler/compile.h>
#include <compiler/init.h>
#include <analysis.h>
#include <ast.h>
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>


// Analyse the program ast.current, with warnings
static void analyse(void)
{
    resolve_lines(ast.current);
    collect_data(ast.current);
    resolve_variables(ast.current, true);
    build_cfg(ast.current);
    analysis_check_prog(ast.current);
    warn_gosubs(ast.current);
}


// Add 'prog' to the program complex
static void add_prog(ast_prog* prog)
{
    if (compiler.complex.count == compiler.complex.cap) {
        compiler.complex.cap = compiler.complex.cap ? compiler.complex.cap * 2 : 4;
        compiler.complex.progs = (ast_prog**)xrealloc(compiler.complex.progs,
            alloc_mul(compiler.complex.cap, sizeof(ast_prog*)));
    }
    compiler.complex.progs[compiler.complex.count++] = prog;
}


// Add the LOAD 'stmt' to the program complex, its target not known yet;
// 'user' is unused
static void add_load(void* user, ast_stmt* stmt)
{
    unused(user);
    if (stmt->tag != s_LOAD) {
        return;
    }
    if (compiler.complex.load_count == compiler.complex.load_cap) {
        size_t cap = compiler.complex.load_cap ? compiler.complex.load_cap * 2 : 8;
        compiler.complex.loads = (const ast_stmt**)xrealloc((void*)compiler.complex.loads,
            alloc_mul(cap, sizeof(const ast_stmt*)));
        compiler.complex.targets = (size_t*)xrealloc(compiler.complex.targets,
            alloc_mul(cap, sizeof(size_t)));
        compiler.complex.load_cap = cap;
    }
    compiler.complex.loads[compiler.complex.load_count] = stmt;
    compiler.complex.targets[compiler.complex.load_count] = 0;
    ++compiler.complex.load_count;
}


// Begin an error at the LOAD 'stmt' of 'prog', which the caller writes with
// msg_print() and ends with msg_report()
static void begin_load_error(const ast_prog* prog, const ast_stmt* stmt)
{
    location loc = { ast_prog_file(prog), stmt->line->lineno };
    msg_begin(msg_class_error, &loc);
    msg_prog_line(stmt->line->source, stmt->source_pos);
}


// The index in the program complex of the program that the LOAD 'stmt' of
// 'prog' loads: one found already, by the path of its file, or one that is
// loaded, analysed and added now. As LOAD does, the name is looked up in
// the directory of 'prog'
static size_t load_target(const ast_prog* prog, const ast_stmt* stmt)
{
    if (stmt->param.count == 0 || stmt->param.items[0]->tag != e_string) {
        begin_load_error(prog, stmt);
        msg_print("LOAD in a program needs a constant name, as the compiler builds in the "
                  "programs that are loaded");
        msg_report();
    }
    char_range name = stmt->param.items[0]->known.string.value;
    file_spec spec;
    fspec_result result = fspec_parse(&spec, name);
    if (result != fspec_ok) {
        begin_load_error(prog, stmt);
        msg_print("\"$R\": $Z", name, fspec_problem(result));
        msg_report();
    }
    path_parts parts;
    path_split(&parts, ast_prog_file(prog));
    char_range dir = path_directory(&parts);
    io_file file;
    if (!fspec_open(&file, &spec, dir)) {
        begin_load_error(prog, stmt);
        msg_print("Program not found: \"$R\"", name);
        msg_report();
    }
    ustring path = ustr_get_z(file.path);
    io_close(&file);
    for (size_t i = 0; i < compiler.complex.count; ++i) {
        if (compiler.complex.progs[i]->open_path == path) {
            return i;
        }
    }
    ast_prog* primary = ast.current;
    ast.current = NULL;
    parse_prog(&spec, dir, NULL);
    analyse();
    add_prog(ast.current);
    ast.current = primary;
    return compiler.complex.count - 1;
}


// Load and analyse a program, and the programs it loads, and they load
// What the analysis of the stack found, which the code generator would use,
// is forgotten in 'stmt'
static void forget_stack(void* user, ast_stmt* stmt)
{
    (void)user;
    stmt->analysis.matches = NULL;
    stmt->analysis.static_frame = false;
}


void compile_load(const char* name, bool optimize)
{
    file_spec spec;
    fspec_result result = fspec_parse(&spec, range_z(name));
    if (result != fspec_ok) {
        msg_error("$Z: $Z", name, fspec_problem(result));
    }
    if (!parse_prog(&spec, range_z(""), NULL)) {
        msg_error("Program not found: $Z", name);
    }
    analyse();
    compiler.complex.count = 0;
    compiler.complex.load_count = 0;
    add_prog(ast.current);
    for (size_t k = 0; k < compiler.complex.count; ++k) {
        size_t first = compiler.complex.load_count;
        ast_visit_stmts(compiler.complex.progs[k], add_load, NULL);
        size_t last = compiler.complex.load_count;
        for (size_t i = first; i < last; ++i) {
            compiler.complex.targets[i] = codegen_load_to_memory(compiler.complex.loads[i])
                                        ? k
                                        : load_target(compiler.complex.progs[k],
                                                      compiler.complex.loads[i]);
        }
    }
    if (optimize) {
        analyse_integers(compiler.complex.progs, compiler.complex.count);
        return;
    }
    for (size_t k = 0; k < compiler.complex.count; ++k) {
        ast_visit_stmts(compiler.complex.progs[k], forget_stack, NULL);
    }
}


void compile_unload(void)
{
    for (size_t i = 1; i < compiler.complex.count; ++i) {
        ast_free_prog(compiler.complex.progs[i]);
    }
    compiler.complex.count = 0;
    compiler.complex.load_count = 0;
    if (ast.current) {
        ast_free_prog(ast.current);
        ast.current = NULL;
    }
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
        options->disks[i].path = NULL;
        options->disks[i].image = false;
        options->disks[i].embed = false;
        options->disks[i].read_only = false;
    }
    options->args = "AR";
    options->args_given = false;
    options->optimize = true;
    options->roms = NULL;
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


// Ignores every file, for checking that a directory can be read
static void ignore_file(void* user, const char* name, uint64_t size)
{
    (void)user;
    (void)name;
    (void)size;
}


void compile_disk_option(compile_options* options, const char* arg)
{
    char_range text = range_z(arg);
    size_t i = 0;
    unsigned device = 0;
    while (i < text.len && is_digit(text.str[i]) && device < 100) {
        device = device * 10 + (unsigned)(text.str[i++] - '0');
    }
    if (i == 0 || i >= text.len || text.str[i] != ':' || i + 1 == text.len
        || text.str[i + 1] == ',') {
        msg_error("--disk $Z: give DEVICE:PATH, such as 8:.", arg);
    }
    if (device < 8 || device > 15) {
        msg_error("--disk $Z: the device must be 8 to 15", arg);
    }
    // The path ends at the first ',', after which come the modes
    char_range rest = range_n(text.str + i + 1, text.len - i - 1);
    const char* comma = (const char*)memchr(rest.str, ',', rest.len);
    size_t path_len = comma ? (size_t)(comma - rest.str) : rest.len;
    bool embed = false;
    bool ro = false;
    bool rw = false;
    while (comma) {
        const char* begin = comma + 1;
        const char* end = rest.str + rest.len;
        comma = (const char*)memchr(begin, ',', (size_t)(end - begin));
        char_range mode = range_n(begin, (size_t)((comma ? comma : end) - begin));
        if (equals_rz(mode, "embed")) {
            embed = true;
        } else if (equals_rz(mode, "ro")) {
            ro = true;
        } else if (equals_rz(mode, "rw")) {
            rw = true;
        } else {
            msg_error("--disk $Z: the modes are embed, ro and rw, not \"$R\"", arg, mode);
        }
    }
    if (ro && rw) {
        msg_error("--disk $Z: a disk cannot be both ro and rw", arg);
    }
    char* path = (char*)xmalloc(path_len + 1);
    memcpy(path, rest.str, path_len);
    path[path_len] = '\0';
    path_parts parts;
    path_split(&parts, path);
    bool image = iequals_rz(path_extension(&parts), ".d64");
    if (image && embed) {
        drive_image read;
        const char* problem = codegen_read_image(path, &read);
        if (problem) {
            msg_error("--disk $Z: $Z", arg, problem);
        }
        d64_image_free(&read);
    } else if (embed && !dir_embedded_files(path, ignore_file, NULL)) {
        msg_error("--disk $Z: the directory $Z cannot be read", arg, path);
    }
    disk_option* disk = &options->disks[device - 8];
    disk->path = path;
    disk->image = image;
    disk->embed = embed;
    disk->read_only = embed ? !rw : ro;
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
    char_buffer roms[3];
    static const char* const rom_files[3] = { "basic.rom", "kernal.rom", "chargen.rom" };
    static const size_t rom_sizes[3] = { 8192, 8192, 4096 };
    for (size_t i = 0; i < 3; ++i) {
        codegen.roms[i] = NULL;
        cbuf_init(&roms[i], 0);
        if (options->roms) {
            char_buffer path;
            cbuf_init(&path, 0);
            cbuf_putz(&path, options->roms);
            cbuf_putc(&path, '/');
            cbuf_putz(&path, rom_files[i]);
            cbuf_load_bin(&roms[i], cbuf_getz(&path));
            if (roms[i].len != rom_sizes[i]) {
                msg_error("--roms: $Z has $N bytes, but must have $N", cbuf_getz(&path),
                          roms[i].len, rom_sizes[i]);
            }
            cbuf_free(&path);
            codegen.roms[i] = (const unsigned char*)roms[i].str;
        }
    }
    codegen.progs = NULL;
    codegen.prog_count = 0;
    codegen.bas_files = NULL;
    codegen.loads = NULL;
    codegen.load_targets = NULL;
    codegen.load_count = 0;
    const char** bas_files = NULL;
    if (compiler.complex.load_count > 0) {
        bas_files = xmalloc_array(const char*, compiler.complex.count);
        for (size_t i = 0; i < compiler.complex.count; ++i) {
            const char* file = ast_prog_file(compiler.complex.progs[i]);
            path_split(&parts, file);
            bas_files[i] = options->debug && !iequals_rz(path_extension(&parts), ".prg")
                         ? file : NULL;
        }
        codegen.progs = (const ast_prog* const*)compiler.complex.progs;
        codegen.prog_count = compiler.complex.count;
        codegen.bas_files = bas_files;
        codegen.loads = compiler.complex.loads;
        codegen.load_targets = compiler.complex.targets;
        codegen.load_count = compiler.complex.load_count;
    }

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
    for (size_t i = 0; i < 3; ++i) {
        cbuf_free(&roms[i]);
    }
    xfree((void*)bas_files);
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


// Compile the C program. Floating point is as IEEE 754 says, with one
// rounding for each operation, so a program gives the same results on all
// computers: GCC and Clang may otherwise make a*b+c one fused instruction,
// as they do by default on ARM, and that rounds once (-ffp-contract=off);
// Microsoft's compiler does not by default (-fp:precise)
// Without -g, NDEBUG is defined, so the assert() checks of the run-time
// support, which are of the runtime itself, not of the BASIC program, are
// left out: they cost time, as for each string made from ASCII
void compile_c(const char* c_path, const char* exe_path, const compile_options* options)
{
    const char* cc = options->cc ? options->cc : DEFAULT_CC;
    char_buffer fe;
    cbuf_init(&fe, 0);
    const char* argv[10];
    size_t argc = 0;
    argv[argc++] = cc;
    if (is_msc(cc)) {
        cbuf_putz(&fe, "-Fe:");
        cbuf_putz(&fe, exe_path);
        argv[argc++] = "-nologo";
        argv[argc++] = options->debug ? "-Zi" : "-O2";
        if (!options->debug) {
            argv[argc++] = "-DNDEBUG";
        }
        argv[argc++] = "-fp:precise";
        argv[argc++] = cbuf_getz(&fe);
        argv[argc++] = c_path;
    } else {
        argv[argc++] = options->debug ? "-g" : "-O2";
        if (!options->debug) {
            argv[argc++] = "-DNDEBUG";
        }
        argv[argc++] = "-ffp-contract=off";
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
