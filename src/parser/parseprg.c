#include <ast.h>
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>


enum { opt_a, opt_c };

static const cmdline_opt opts[] = {
    { "-a", NULL, NULL, "Analyse the program as well, and write the results" },
    { "-c", NULL, NULL, "Compact form: a line per line of the program" },
};

static const cmdline_spec spec = {
    "[OPTION...] NAME",
    "Load and parse the BASIC program NAME, found as by LOAD, and write its syntax\n"
    "tree, with a node per line. The tree is checked first.\n",
    opts, elements(opts)
};


// Parse a program and write its tree, as 'spec' says
int main(int argc, char* argv[])
{
    init_runtime(argc, argv);
    init_common();
    init_ast();
    init_parser();

    bool analysis = false;
    bool compact = false;
    while (cmdline_option()) {
        const char* arg = NULL;
        switch (cmdline_take(&spec, &arg)) {
            case opt_a: analysis = true; break;
            case opt_c: compact = true; break;
            default:    break;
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
