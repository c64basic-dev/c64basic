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


static void print_varref(ast_expr* expr)
{
    printf("used_name=%s normalized_name=%s type=%s",
        expr->u.varref.used_name->text.str,
        expr->u.varref.normalized->text.str,
        v_name(expr->u.varref.type)
    );
}


static void print_number(ast_expr* expr)
{
    digit_buffer buf;
    if (!expr->u.number.got_value) {
        printf("floating ");
    } else {
        printf("floating=%s ", float_to_dec(&buf, expr->u.number.value));
        if (expr->u.number.int_val.good) {
            if (expr->u.number.int_val.got_value) {
                printf("integer=%lld ", (long long)expr->u.number.int_val.value);
            } else {
                printf("integer=? ");
            }
            printf("range=[");
            if (expr->u.number.int_val.min_value != INT64_MIN) {
                printf("%lld", (long long)expr->u.number.int_val.min_value);
            } else {
                printf("unlimited");
            }
            printf("..");
            if (expr->u.number.int_val.max_value != INT64_MAX) {
                printf("%lld", (long long)expr->u.number.int_val.max_value);
            } else {
                printf("unlimited");
            }
            printf("] ");
        }
    }
}


static void print_string(ast_expr* expr)
{
    if (expr->u.string.got_value) {
        printf("value=\"%.*s\" ", (int)expr->u.string.value.len, expr->u.string.value.str);
    }
    if (expr->u.string.max_codes == SIZE_MAX) {
        printf("codes=[%llu..] ", (unsigned long long)expr->u.string.min_codes);
    } else {
        printf("codes=[%llu..%llu] ", (unsigned long long)expr->u.string.min_codes, (unsigned long long)expr->u.string.max_codes);
    }
    if (expr->u.string.max_units == SIZE_MAX) {
        printf("units=[%llu..] ", (unsigned long long)expr->u.string.min_units);
    } else {
        printf("units=[%llu..%llu] ", (unsigned long long)expr->u.string.min_units, (unsigned long long)expr->u.string.max_units);
    }
}


static void print_expr(ast_expr* expr)
{
    ++level;
    indent();
    printf("%s: type=%s ", e_name(expr->tag), r_name(expr->result));
    switch (expr->result) {
        case r_lineno: print_lineno(expr); break;
        // TODO: case r_varref: print_varref(expr); break;
        // TODO: case r_FN    : print_varref(expr); break;
        case r_number: print_number(expr); break;
        case r_string: print_string(expr); break;
        default:
            switch (expr->tag) {
                case e_varref: print_varref(expr); break;
                case e_FN    : print_varref(expr); break;
                default      : break;
            }
    }
    printf("\n");
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        print_expr(expr->arguments.elements[i]);
    }
    --level;
}


static void print_data(const ast_data_list* list)
{
    ++level;
    for (size_t i = 0; i < list->count; ++i) {
        const ast_data_item* item = &list->items[i];
        indent();
        printf("text='%.*s' codes=%llu",
            (int)item->text.len, item->text.str, (unsigned long long)item->codes);
        if (item->is_number) {
            digit_buffer buf;
            printf(" number=%s", float_to_dec(&buf, item->number.value));
            if (item->number.int_val.good) {
                printf(" integer=%lld", (long long)item->number.int_val.value);
            }
        }
        printf("\n");
    }
    --level;
}


static void print_statements(const ast_statement_list* list)
{
    for (const ast_statement* stmt = list->first; stmt; stmt = stmt->next) {
        indent();
        printf("Statement %s\n", s_name(stmt->tag));
        for (size_t i = 0; i < stmt->param.count; ++i) {
            print_expr(stmt->param.elements[i]);
        }
        if (stmt->tag == s_IF) {
            ++level;
            indent();
            printf("Body\n");
            ++level;
            print_statements(&stmt->u.body);
            level -= 2;
        } else if (stmt->tag == s_DATA) {
            print_data(&stmt->u.data);
        }
    }
}


static void println_parse(const char* text)
{
    ast_line* line = parse_line(text, NULL);
    if (line->lineno != NO_LINE_NUMBER) {
        printf("LINE %llu\n", (unsigned long long)line->lineno);
    } else {
        printf("LINE not present\n");
    }
    print_statements(&line->statements);
    ast_free_line(line);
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
