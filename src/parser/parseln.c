#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>


static void lex_line(const char* line)
{
    lex_start(line);
    do {
        lex_next();
        const char* name = token_name(parser.lex.tag);
        printf("%-20s '%.*s'", name, (int)parser.lex.text.len, parser.lex.text.str);
        switch (parser.lex.tag) {
            case t_identifier:
            case t_line_number:
            case t_literal_int:
            case t_literal_float:
                printf("  (no_spaces='%s')", cbuf_getz(&parser.lex.no_spaces));
                break;
            default:
                break;
        }
        printf("\n");
    } while (parser.lex.tag != t_eol);
}


int main(int argc, char* argv[])
{
    bool lex_only = false;

    init_runtime(argc, argv);
    init_common();
    init_parser();

    while (cmdline_option()) {
        const char* arg = cmdline_shift();
        if (equals_zz(arg, "-l")) {
            lex_only = true;
        } else {
            panic("Bad option: $Z", arg);
        }
    }

    char_buffer buf;
    cbuf_init(&buf, 0);
    cmdline_rest(&buf);
    if (lex_only) {
        lex_line(cbuf_getz(&buf));
    } else {
        panic("No default mode"); // TODO
    }
    cbuf_free(&buf);

    return EXIT_SUCCESS;
}
