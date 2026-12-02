#include <ast/info.h>
#include <ast/types.h>
#include <common.h>
#include <runtime.h>
#include <testing.h>
#include <stdbool.h>
#include <string.h>
#include "test_ast.h"


// Whether 'description' is valid as described in <ast/info.h>: in each
// alternative, letters for elements, '*' only after one of them, at most one
// '|', and '=' not first
static bool valid_description(const char* description)
{
    bool first = true;
    bool letter_before = false;
    bool optional = false;
    for (const char* p = description; ; ++p) {
        char ch = *p;
        if (ch == '\0' || ch == '/') {
            if (ch == '\0') {
                return true;
            }
            first = true;
            letter_before = false;
            optional = false;
        } else if (ch == '*') {
            if (!letter_before) {
                return false;
            }
            letter_before = false;
        } else if (ch == '|') {
            if (optional) {
                return false;
            }
            optional = true;
            letter_before = false;
        } else if (strchr("NS?=QLVFPD", ch)) {
            if (ch == '=' && first) {
                return false;
            }
            first = false;
            letter_before = true;
        } else {
            return false;
        }
    }
}


// Every tag has a row of its own, with a name and a valid description
static void test_tables(void)
{
    TEST(ast_statement_info_of(s_undefined) == NULL);
    TEST(ast_statement_info_of(s_end_of_values) == NULL);
    for (int s = s_undefined + 1; s < s_end_of_values; ++s) {
        const ast_statement_info* info = ast_statement_info_of((statement_tag)s);
        TEST(info && (int)info->tag == s);
        TEST(info->param && valid_description(info->param));
        TEST(equals_zz(ast_statement_name((statement_tag)s), info->name));
    }

    TEST(ast_expr_info_of(e_undefined) == NULL);
    TEST(ast_expr_info_of(e_end_of_values) == NULL);
    for (int e = e_undefined + 1; e < e_end_of_values; ++e) {
        const ast_expr_info* info = ast_expr_info_of((expr_tag)e);
        TEST(info && (int)info->tag == e);
        TEST(info->arguments && valid_description(info->arguments));
        TEST(info->result != '\0' && strchr("NSL-*", info->result));
        TEST(equals_zz(ast_expr_name((expr_tag)e), info->name));
    }
}


// Names of tags, also of those that are not valid in a tree
static void test_names(void)
{
    TEST(equals_zz(ast_statement_name(s_undefined), "(undefined)"));
    TEST(equals_zz(ast_statement_name(s_end_of_values), "(bad)"));
    TEST(equals_zz(ast_statement_name(s_GET_hash), "GET#"));
    TEST(equals_zz(ast_expr_name(e_undefined), "(undefined)"));
    TEST(equals_zz(ast_expr_name(e_end_of_values), "(bad)"));
    TEST(equals_zz(ast_expr_name(e_MID_dollar), "MID$"));
    for (int s = s_undefined + 1; s < s_end_of_values; ++s) {
        const char* name = ast_statement_name((statement_tag)s);
        TEST(!equals_zz(name, "(undefined)") && !equals_zz(name, "(bad)"));
    }
    for (int e = e_undefined + 1; e < e_end_of_values; ++e) {
        const char* name = ast_expr_name((expr_tag)e);
        TEST(!equals_zz(name, "(undefined)") && !equals_zz(name, "(bad)"));
    }
}


// Tests of info.c
void test_info(void)
{
    test_tables();
    test_names();
}
