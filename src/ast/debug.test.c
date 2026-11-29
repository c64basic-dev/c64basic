#include <ast.h>
#include <testing.h>
#include "test_ast.h"


// Tests of debug.c
void test_debug(void)
{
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
