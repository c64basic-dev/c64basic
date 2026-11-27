#include "parser/ast.h"
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>


static void println_lex(const char* text)
{
    lex_start(text);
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


static size_t level = 0;


static void indent(void)
{
    for (size_t i = 0; i < level; ++i) {
        printf("    ");
    }
}


static void print_lineno(ast_expr* expr)
{
    line_number lineno = expr->u.lineno;
    if (lineno == NO_LINE_NUMBER) {
        printf("(no line number)");
    } else {
        printf("%llu", (unsigned long long)expr->u.lineno);
    }
}


static void print_expr(ast_expr* expr)
{
    ++level;
    indent();
    printf("%s: ", expr_name(expr->tag));
    switch (expr->tag) {
        case e_line_number:
            print_lineno(expr);
            break;
        default:
            break;
    }
    printf("\n");
    --level;
}


static void println_parse(const char* text)
{
    ast_line* line = parse_line(text);
    if (line->lineno != NO_LINE_NUMBER) {
        printf("LINE %llu\n", (unsigned long long)line->lineno);
    } else {
        printf("LINE not present\n");
    }
    for (ast_statement* stmt = line->statements.first; stmt; stmt = stmt->next) {
        printf("Statement %s\n", statement_name(stmt->tag));
        for (size_t i = 0; i < stmt->param.count; ++i) {
            print_expr(stmt->param.elements[i]);
        }
    }
}


typedef enum {
    main_lex,
    main_parse,
} main_mode;


int main(int argc, char* argv[])
{
    main_mode mode = main_parse;

    init_runtime(argc, argv);
    init_common();
    init_parser();

    while (cmdline_option()) {
        const char* arg = cmdline_shift();
        if (equals_zz(arg, "-l")) {
            mode = main_lex;
        } else {
            panic("Bad option: $Z", arg);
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
