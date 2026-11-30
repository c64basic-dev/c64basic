#include <ast.h>
#include <common.h>
#include <runtime.h>
#include <testing.h>
#include <stdbool.h>
#include "test_ast.h"


// Test if 'line' is dumped as 'expect'
static bool dumps_as(const ast_line* line, const char* expect)
{
    char_buffer buf;
    cbuf_init(&buf, 0);
    ast_dump_line(&buf, line);
    bool equal = equals_zz(cbuf_getz(&buf), expect);
    cbuf_free(&buf);
    return equal;
}


// Creates a number node with an integer value
static ast_expr* new_int(integer value)
{
    ast_expr* expr = ast_new_expr(e_number, r_number);
    expr->u.number.value = (floating)value;
    expr->u.number.int_val.good = true;
    expr->u.number.int_val.got_value = true;
    expr->u.number.int_val.value = value;
    return expr;
}


// The compact form written by ast_dump_line()
static void test_dump(void)
{
    mem_region* saved = ast.region;
    ast_line* line = ast_new_line(NULL, "");
    ast.region = line->region;
    TEST(dumps_as(line, ""));

    line->lineno = 10;
    TEST(dumps_as(line, "10"));

    ast_statement* let = ast_new_statement(s_LET);
    ast_expr* var = ast_new_expr(e_varref, r_number);
    var->u.varref.used_name = ustr_get_z("ABC");
    var->u.varref.type = v_integer_array;
    ast_add_expr(&var->arguments, new_int(1));
    ast_add_expr(&let->param, var);
    ast_expr* add = ast_new_expr(e_add, r_number);
    ast_add_expr(&add->arguments, new_int(-2));
    ast_expr* half = ast_new_expr(e_number, r_number);
    half->u.number.value = 0.5;
    ast_add_expr(&add->arguments, half);
    ast_add_expr(&let->param, add);
    ast_add_statement(&line->statements, let);
    TEST(dumps_as(line, "10 LET(ABC%(1), add(-2, .5))"));

    ast_statement* list = ast_new_statement(s_LIST);
    ast_add_expr(&list->param, ast_new_lineno(0));
    ast_add_expr(&list->param, ast_new_lineno(NO_LINE_NUMBER - 1));
    ast_add_statement(&line->statements, list);
    ast_add_statement(&line->statements, ast_new_statement(s_END));
    TEST(dumps_as(line, "10 LET(ABC%(1), add(-2, .5)): LIST(#0, #max): END"));

    line->lineno = NO_LINE_NUMBER;
    TEST(dumps_as(line, "LET(ABC%(1), add(-2, .5)): LIST(#0, #max): END"));

    ast_statement* outer = ast_new_statement(s_IF);
    ast_add_expr(&outer->param, new_int(1));
    ast_statement* inner = ast_new_statement(s_IF);
    ast_add_expr(&inner->param, new_int(0));
    ast_add_statement(&outer->u.body, inner);
    ast_add_statement(&outer->u.body, ast_new_statement(s_STOP));
    ast_add_statement(&line->statements, outer);
    TEST(dumps_as(line, "LET(ABC%(1), add(-2, .5)): LIST(#0, #max): END: IF(1) {IF(0) {}: STOP}"));

    ast.region = saved;
    ast_free_line(line);
}


// Tests of debug.c
void test_debug(void)
{
    test_dump();

    TEST(equals_zz(r_name(r_undefined), "(undefined)"));
    TEST(equals_zz(r_name(r_end_of_values), "(bad)"));
    for (int r = r_undefined + 1; r < r_end_of_values; ++r) {
        const char* name = r_name((result_type)r);
        TEST(!equals_zz(name, "(undefined)"));
        TEST(!equals_zz(name, "(bad)"));
    }

    TEST(equals_zz(v_name(v_undefined), "(undefined)"));
    TEST(equals_zz(v_name(v_end_of_values), "(bad)"));
    for (int v = v_undefined + 1; v < v_end_of_values; ++v) {
        const char* name = v_name((varref_type)v);
        TEST(!equals_zz(name, "(undefined)"));
        TEST(!equals_zz(name, "(bad)"));
    }

    TEST(equals_zz(s_name(s_undefined), "(undefined)"));
    TEST(equals_zz(s_name(s_end_of_values), "(bad)"));
    for (int s = s_undefined + 1; s < s_end_of_values; ++s) {
        const char* name = s_name((statement_tag)s);
        TEST(!equals_zz(name, "(undefined)"));
        TEST(!equals_zz(name, "(bad)"));
    }

    TEST(equals_zz(e_name(e_undefined), "(undefined)"));
    TEST(equals_zz(e_name(e_end_of_values), "(bad)"));
    for (int e = e_undefined + 1; e < e_end_of_values; ++e) {
        const char* name = e_name((expr_tag)e);
        TEST(!equals_zz(name, "(undefined)"));
        TEST(!equals_zz(name, "(bad)"));
    }
}
