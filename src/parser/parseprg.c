#include <ast.h>
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>


// Load and parse a BASIC program and write its syntax tree:
//   parseprg [-a] [-c] NAME
// NAME is found as by LOAD. The tree is written with a node per line, or with
// -c in the compact form, a line per line of the program. With -a the program
// is analysed as well, and the results are written too. The tree is checked
// with ast_check_prog() first
int main(int argc, char* argv[])
{
    init_runtime(argc, argv);
    init_common();
    init_ast();
    init_parser();

    bool analysis = false;
    bool compact = false;
    while (cmdline_option()) {
        const char* arg = cmdline_shift();
        if (equals_zz(arg, "-a")) {
            analysis = true;
        } else if (equals_zz(arg, "-c")) {
            compact = true;
        } else {
            msg_error("Bad option: $Z", arg);
        }
    }
    if (!cmdline_more()) {
        msg_error("Usage: parseprg [-a] [-c] NAME");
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
    if (!parse_prog(&spec, range_z(""), NULL)) {
        msg_error("Program not found: $Z", name);
    }
    if (analysis) {
        resolve_lines(ast.current);
        collect_data(ast.current);
    }
    ast_check_prog(ast.current, analysis);

    char_buffer out;
    cbuf_init(&out, 0);
    if (compact) {
        ast_dump_prog(&out, ast.current, analysis);
    } else {
        ast_dump_prog_tree(&out, ast.current, analysis);
    }
    fputs(cbuf_getz(&out), stdout);
    cbuf_free(&out);
    ast_free_prog(ast.current);
    ast.current = NULL;

    return EXIT_SUCCESS;
}
