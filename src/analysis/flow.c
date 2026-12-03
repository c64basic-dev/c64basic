#include <analysis.h>
#include <ast.h>
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <stdio.h>
#include <stdlib.h>


static const cmdline_spec spec = {
    "NAME",
    "Load the BASIC program NAME, found as by LOAD, find its control flow graph and\n"
    "write it: its basic blocks, their statements and the edges between them. The\n"
    "other analysis is run too, without warnings, so all of it can be checked.\n",
    NULL, 0
};


// Write the control flow graph of a program, as 'spec' says
int main(int argc, char* argv[])
{
    init_runtime(argc, argv);
    init_common();
    init_ast();
    init_parser();
    init_analysis();

    while (cmdline_option()) {
        const char* arg = NULL;
        cmdline_take(&spec, &arg);
    }
    if (!cmdline_more()) {
        cmdline_bad(&spec);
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
    resolve_lines(ast.current);
    collect_data(ast.current);
    resolve_variables(ast.current, false);
    build_cfg(ast.current);
    analysis_check_prog(ast.current);

    char_buffer out;
    cbuf_init(&out, 0);
    dump_cfg(&out, ast.current);
    fputs(cbuf_getz(&out), stdout);
    cbuf_free(&out);
    ast_free_prog(ast.current);
    ast.current = NULL;

    return EXIT_SUCCESS;
}
