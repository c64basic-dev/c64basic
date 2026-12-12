#include <ast.h>
#include <analysis.h>
#include <common.h>
#include <compiler.h>
#include <parser.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>


// The directory a program name must have to be run from the working
// directory, rather than looked up by the shell
#ifdef _WIN32
    #define HERE ".\\"
#else
    #define HERE "./"
#endif


// The options
enum {
    opt_o, opt_g, opt_O0, opt_S, opt_save_temps, opt_run, opt_cc, opt_disk, opt_args, opt_no_args,
    opt_roms
};

static const cmdline_opt opts[] = {
    { "-o",          NULL,           "FILE", "Name of the program, or of the C program with -S" },
    { "-g",          NULL,           NULL,   "For debugging, with #line into the BASIC program" },
    { "-O0",         NULL,           NULL,   "No optimizing, every check kept, for comparing" },
    { "-S",          NULL,           NULL,   "Only write the C program" },
    { "-save-temps", "--save-temps", NULL,   "Keep the C program" },
    { "-run",        NULL,           NULL,   "Run the program, with ARGS, and remove it" },
    { "--cc",        NULL,           "CMD",  "The C compiler, by default " DEFAULT_CC },
    { "--disk",      NULL,           "DEV:PATH[,MODE]", "Device 8-15 is PATH, by default 8:.; MODE embed, ro, rw" },
    { "--args",      NULL,           "[NAME]", "The arguments in NAME$(1) on, their number in NAME%; AR" },
    { "--no-args",   NULL,           NULL,   "The arguments are not given to the program" },
    { "--roms",      NULL,           "DIR",  "The ROMs basic.rom, kernal.rom and chargen.rom in DIR" },
};

static const cmdline_spec spec = {
    "[OPTION...] NAME [ARGS...]",
    "Compile the BASIC program NAME, found as by LOAD, to a program in the working\n"
    "directory with the name of the BASIC program, without directory and extension.\n"
    "With -run, the arguments after NAME go to the program, as do --stopwatch and\n"
    "--keep-case for its runtime, and the exit status is that of the program.\n",
    opts, elements(opts)
};


// Run the program 'exe_path' with the rest of the command line as it is, "--"
// included, so not through cmdline_shift(), which takes "--" away. Returns
// its exit status
static int run(const char* exe_path)
{
    char_buffer run_path;
    cbuf_init(&run_path, 0);
    path_parts parts;
    path_split(&parts, exe_path);
    if (path_directory(&parts).len == 0) {
        cbuf_putz(&run_path, HERE);
    }
    cbuf_putz(&run_path, exe_path);
    size_t count = 0;
    const char** args = xmalloc_array(const char*, runtime.cmdline.argc + 1);
    args[count++] = cbuf_getz(&run_path);
    while (runtime.cmdline.shift < runtime.cmdline.argc) {
        args[count++] = runtime.cmdline.argv[runtime.cmdline.shift++];
    }
    args[count] = NULL;
    int status = process_run(args);
    xfree((void*)args);
    if (status < 0) {
        msg_error("The program could not be run: $Z", cbuf_getz(&run_path));
    }
    cbuf_free(&run_path);
    return status;
}


// Compile a BASIC program, as 'spec' says
int main(int argc, char* argv[])
{
    init_runtime(argc, argv);
    init_common();
    init_ast();
    init_parser();
    init_analysis();
    init_compiler();

    compile_options options;
    compile_default_options(&options);
    const char* output = NULL;
    bool only_c = false;
    bool run_it = false;
    while (cmdline_option()) {
        const char* arg = NULL;
        switch (cmdline_take(&spec, &arg)) {
            case opt_o:          output = arg; break;
            case opt_g:          options.debug = true; break;
            case opt_O0:         options.optimize = false; break;
            case opt_S:          only_c = true; break;
            case opt_save_temps: options.save_temps = true; break;
            case opt_run:        run_it = true; break;
            case opt_cc:         options.cc = arg; break;
            case opt_disk:       compile_disk_option(&options, arg); break;
            case opt_args:       compile_args_option(&options, arg); break;
            case opt_no_args:    options.args = NULL; break;
            case opt_roms:       options.roms = arg; break;
            default:             break;
        }
    }
    if (!cmdline_more()) {
        cmdline_bad(&spec);
    }
    const char* name = cmdline_shift();
    // Not cmdline_more(), which would take a "--" for the program away
    if (runtime.cmdline.shift < runtime.cmdline.argc && !run_it) {
        msg_error("Only one program can be given; arguments for it need -run");
    }
    if (only_c && run_it) {
        msg_error("-S and -run cannot be used together");
    }

    compile_load(name, options.optimize);
    char_buffer dir;
    char_buffer exe_path;
    char_buffer c_path;
    cbuf_init(&dir, 0);
    cbuf_init(&exe_path, 0);
    cbuf_init(&c_path, 0);
    int status = EXIT_SUCCESS;
    if (only_c) {
        if (output) {
            cbuf_putz(&c_path, output);
        } else {
            compile_default_name(&c_path, ".c");
        }
        compile_write_c(cbuf_getz(&c_path), &options);
    } else {
        // -run without -o makes a program of its own, to be removed
        bool temporary = run_it && !output;
        if (output) {
            cbuf_putz(&exe_path, output);
        } else if (temporary) {
            compile_temp_names(&dir, &exe_path, options.save_temps);
        } else {
            compile_default_name(&exe_path, PROGRAM_EXT);
        }
        compile_c_name(&c_path, cbuf_getz(&exe_path));
        compile_write_c(cbuf_getz(&c_path), &options);
        compile_c(cbuf_getz(&c_path), cbuf_getz(&exe_path), &options);
        compile_unload();
        if (run_it) {
            status = run(cbuf_getz(&exe_path));
            if (temporary) {
                compile_remove_temp(cbuf_getz(&dir), cbuf_getz(&exe_path), options.save_temps);
            }
        }
    }
    cbuf_free(&c_path);
    cbuf_free(&exe_path);
    cbuf_free(&dir);
    compile_unload();
    return status;
}
