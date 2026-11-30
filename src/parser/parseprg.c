#include <ast.h>
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>


// Load and parse a BASIC program and write its syntax tree:
//   parseprg [-a] NAME
// NAME is found as by LOAD. With -a the program is analysed as well, and the
// results are written too
int main(int argc, char* argv[])
{
    init_runtime(argc, argv);
    init_common();
    init_ast();
    init_parser();

    bool analysis = false;
    while (cmdline_option()) {
        const char* arg = cmdline_shift();
        if (equals_zz(arg, "-a")) {
            analysis = true;
        } else {
            msg_error("Bad option: $Z", arg);
        }
    }
    if (!cmdline_more()) {
        msg_error("Usage: parseprg [-a] NAME");
    }
    const char* name = cmdline_shift();
    if (cmdline_more()) {
        msg_error("Only one program can be given");
    }

    file_spec spec;
    fspec_result result = fspec_parse(&spec, range_z(name));
    if (result != fspec_ok) {
        msg_error("$Z: $Z", name, fspec_problem(result));
    }
    if (!parse_program(&spec, range_z(""), NULL)) {
        msg_error("Program not found: $Z", name);
    }
    if (analysis) {
        resolve_lines();
        collect_data();
    }

    char_buffer out;
    cbuf_init(&out, 0);
    ast_dump_program(&out, ast.current, analysis);
    fputs(cbuf_getz(&out), stdout);
    cbuf_free(&out);
    ast_free_program(ast.current);
    ast.current = NULL;

    return EXIT_SUCCESS;
}
