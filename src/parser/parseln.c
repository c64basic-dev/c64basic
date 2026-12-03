#include <ast.h>
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>


static void println_lex(const char* text)
{
    lex_start(text);
    do {
        lex_next();
        const char* name = token_name(parser.lex.tag);
        printf("%-20s '%.*s' ", name, (int)parser.lex.text.len, parser.lex.text.str);
        switch (parser.lex.tag) {
            case t_identifier:
            case t_line_number:
            case t_literal_int:
            case t_literal_float:
                printf(" no_spaces=%s ", cbuf_getz(&parser.lex.no_spaces));
                break;
            default:
                break;
        }
        printf("\n");
    } while (parser.lex.tag != t_eol);
}


static void println_parse(const char* text)
{
    ast_line* line = parse_line(text, NULL);
    char_buffer out;
    cbuf_init(&out, 0);
    ast_dump_line_tree(&out, line, false);
    fputs(cbuf_getz(&out), stdout);
    cbuf_free(&out);
    ast_free_line(line);
}


typedef enum {
    main_lex,
    main_parse,
} main_mode;


enum { opt_l };

static const cmdline_opt opts[] = {
    { "-l", NULL, NULL, "Only split the line into tokens, and write them" },
};

static const cmdline_spec spec = {
    "[OPTION...] [LINE...]",
    "Parse the arguments, joined by spaces, as one line of BASIC, and write its\n"
    "syntax tree.\n",
    opts, elements(opts)
};


// Parse a line, as 'spec' says
int main(int argc, char* argv[])
{
    main_mode mode = main_parse;

    init_runtime(argc, argv);
    init_common();
    init_ast();
    init_parser();

    while (cmdline_option()) {
        const char* arg = NULL;
        if (cmdline_take(&spec, &arg) == opt_l) {
            mode = main_lex;
        }
    }

    char_buffer buf;
    cbuf_init(&buf, 0);
    cmdline_rest(&buf);

    switch(mode) {
        case main_lex:
            println_lex(cbuf_getz(&buf));
            break;
        case main_parse:
            println_parse(cbuf_getz(&buf));
            break;
        default:
            assert(false);
            break;
    }

    cbuf_free(&buf);

    return EXIT_SUCCESS;
}
