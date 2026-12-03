#include <analysis/check.h>
#include <analysis/symbols.h>
#include <ast.h>
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <testing.h>
#include <string.h>
#include "test_analysis.h"


// Messages are written here during the tests
static char_buffer written;


// Variables and functions: one symbol for each name and type, where only the
// first two characters of a name count, as on the C64. An array used with
// another number of indices, and FN without DEF FN, give warnings
static void test_resolve_variables(void)
{
    char_buffer out;
    cbuf_init(&out, 0);
    cbuf_init(&written, 0);
    msg_capture(&written);
    ast.current = ast_new_prog(ustr_get_z("PROG"), ustr_get_z("prog.bas"));
    parse_lines(
        "10 DIM A(10),B$(2,3):A=1:AB%=2:ABC$=\"X\"\n"
        "20 A(1)=FN F(A)+LEN(B$(1,2))\n"
        "30 DEF FN F(X)=X*2:PRINT AB$,ABX%\n"
        "40 PRINT A(1,2);FN G(1)\n", NULL);
    resolve_lines(ast.current);
    collect_data(ast.current);
    cbuf_clear(&written);
    resolve_variables(ast.current);
    analysis_check_prog(ast.current);
    TEST(equals_zz(cbuf_getz(&written),
        "40 PRINT A(1,2);FN G(1)\n"
        "         ^\n"
        "prog.bas:40: warning: A() has 2 indices here, but 1 in line 10\n"
        "40 PRINT A(1,2);FN G(1)\n"
        "                ^\n"
        "prog.bas:40: warning: FN G is not defined by DEF FN anywhere\n"));
    ast_dump_prog(&out, ast.current, true);
    const char* dump = cbuf_getz(&out);
    const char* symbols = strstr(dump, "SYMBOLS");
    TEST(symbols && equals_zz(symbols,
        "SYMBOLS A( used 3 with 1 index, B$( used 2 with 2 indices, A used 2, "
        "AB% used 2, AB$ used 2, FN F used 2 defined 1, X used 2, FN G used 1 defined 0\n"));

    // The variables of line 20, and a second run gives the same
    resolve_variables(ast.current);
    const ast_stmt* let = ast.current->lines.items[1]->stmts.first;
    const ast_expr* element = let->param.items[0];
    const ast_expr* fn = let->param.items[1]->arguments.items[0];
    TEST(element->analysis.symbol == ast.current->analysis.symbols.first);
    TEST(equals_rz(fn->analysis.symbol->key->text, "FN F"));
    TEST(fn->analysis.symbol->index == 5);
    TEST(fn->arguments.items[0]->analysis.symbol->index == 2);
    analysis_check_prog(ast.current);

    ast_free_prog(ast.current);
    ast.current = NULL;
    cbuf_free(&out);
    msg_release();
    cbuf_free(&written);
}


// Tests of symbols.c
void test_symbols(void)
{
    test_resolve_variables();
}
