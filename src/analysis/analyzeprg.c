#include <analysis.h>
#include <ast.h>
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>


enum { opt_c };

static const cmdline_opt opts[] = {
    { "-c", NULL, NULL, "Compact form: a line per line of the program" },
};

static const cmdline_spec spec = {
    "[OPTION...] NAME",
    "Load the BASIC program NAME, found as by LOAD, run all analysis of it with\n"
    "warnings, and write its syntax tree with the results, with a node per line.\n"
    "The tree and the results are checked first.\n",
    opts, elements(opts)
};


// Analyse a program and write it, as 'spec' says
int main(int argc, char* argv[])
{
    init_runtime(argc, argv);
    init_common();
    init_ast();
    init_parser();
    init_analysis();

    bool compact = false;
    while (cmdline_option()) {
        const char* arg = NULL;
        if (cmdline_take(&spec, &arg) == opt_c) {
            compact = true;
        }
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
    resolve_variables(ast.current, true);
    build_cfg(ast.current);
    analysis_check_prog(ast.current);
    warn_gosubs(ast.current);
    analyse_integers(&ast.current, 1);

    char_buffer out;
    cbuf_init(&out, 0);
    if (compact) {
        ast_dump_prog(&out, ast.current, true);
    } else {
        ast_dump_prog_tree(&out, ast.current, true);
    }
    fputs(cbuf_getz(&out), stdout);
    cbuf_free(&out);
    ast_free_prog(ast.current);
    ast.current = NULL;

    return EXIT_SUCCESS;
}
