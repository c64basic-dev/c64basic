#include <analysis.h>
#include <ast.h>
#include <common.h>
#include <compiler.h>
#include <parser.h>
#include <runtime.h>
#include <stdlib.h>
#include <string.h>


// The directory a program name must have to be run from the working
// directory, rather than looked up by the shell
#ifdef _WIN32
    #define HERE ".\\"
#else
    #define HERE "./"
#endif


// Compile a BASIC program, as c64basicc does, and run it:
//   c64basic [-cc CC] [-g] [-save-temps] [--args[=NAME] | --no-args] NAME [ARGS...]
// The arguments after NAME go to the program, options of the runtime first,
// such as -time. The compiled program is made in a directory of its own in
// the temporary directory, and removed with it afterwards; with -save-temps
// it is made in the working directory with the name of the BASIC program and
// ".tmp", and kept with the C program. It runs in the working directory.
// Ends with the exit status of the program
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
    while (cmdline_option()) {
        const char* arg = cmdline_shift();
        if (equals_zz(arg, "-cc") && cmdline_more()) {
            options.cc = cmdline_shift();
        } else if (equals_zz(arg, "-g")) {
            options.debug = true;
        } else if (equals_zz(arg, "-save-temps")) {
            options.save_temps = true;
        } else if (equals_zz(arg, "--no-args")) {
            options.args = NULL;
        } else if (equals_zz(arg, "--args")) {
            compile_args_option(&options, NULL);
        } else if (strncmp(arg, "--args=", 7) == 0) {
            compile_args_option(&options, arg + 7);
        } else {
            msg_error("Bad option: $Z", arg);
        }
    }
    if (!cmdline_more()) {
        msg_error("Usage: c64basic [-cc CC] [-g] [-save-temps] [--args[=NAME] | --no-args] NAME [ARGS...]");
    }
    const char* name = cmdline_shift();

    compile_load(name);
    char_buffer dir;
    char_buffer exe_path;
    char_buffer c_path;
    cbuf_init(&dir, 0);
    cbuf_init(&exe_path, 0);
    cbuf_init(&c_path, 0);
    compile_temp_names(&dir, &exe_path, options.save_temps);
    compile_c_name(&c_path, cbuf_getz(&exe_path));
    compile_write_c(cbuf_getz(&c_path), &options);
    compile_c(cbuf_getz(&c_path), cbuf_getz(&exe_path), &options);
    ast_free_prog(ast.current);
    ast.current = NULL;

    // The program and its arguments
    char_buffer run_path;
    cbuf_init(&run_path, 0);
    if (cbuf_len(&dir) == 0) {
        cbuf_putz(&run_path, HERE);
    }
    cbuf_putz(&run_path, cbuf_getz(&exe_path));
    // The rest of the command line as it is, "--" included, so not through
    // cmdline_shift(), which takes "--" away
    size_t count = 1;
    const char** args = xmalloc_array(const char*, argc + 1);
    args[0] = cbuf_getz(&run_path);
    while (runtime.cmdline.shift < runtime.cmdline.argc) {
        args[count++] = runtime.cmdline.argv[runtime.cmdline.shift++];
    }
    args[count] = NULL;
    int status = process_run(args);
    xfree((void*)args);
    compile_remove_temp(cbuf_getz(&dir), cbuf_getz(&exe_path), options.save_temps);
    if (status < 0) {
        msg_error("The program could not be run: $Z", cbuf_getz(&run_path));
    }
    cbuf_free(&run_path);
    cbuf_free(&c_path);
    cbuf_free(&exe_path);
    cbuf_free(&dir);
    return status;
}
