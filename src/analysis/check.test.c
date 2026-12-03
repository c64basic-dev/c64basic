#include <analysis/check.h>
#include <analysis/symbols.h>
#include <ast.h>
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <testing.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stdio.h>
#include "test_analysis.h"


// Messages are written here during the tests
static char_buffer written;


// Check ast.current, which must fail, and test that exactly 'expect' is
// written
static bool fails(const char* expect)
{
    cbuf_clear(&written);
    jmp_buf here;
    jmp_buf* outer = common.on_error;
    common.on_error = &here;
    common.interactive = true;
    bool failed = false;
    if (setjmp(here) == 0) {
        analysis_check_prog(ast.current);
    } else {
        failed = true;
    }
    common.interactive = false;
    common.on_error = outer;
    const char* got = cbuf_getz(&written);
    bool ok = failed && equals_zz(got, expect);
    if (!ok) {
        fprintf(stderr, "expected: %s\ngot:      %s\n", expect, failed ? got : "no error");
    }
    return ok;
}


// Symbols that do not agree with the tree are found
static void test_bad_symbols(void)
{
    ast.current = ast_new_prog(ustr_get_z("PROG"), ustr_get_z("prog.bas"));
    parse_lines("10 A=A\n20 DEF FN F(X)=X\n", NULL);
    resolve_lines(ast.current);
    collect_data(ast.current);

    // Before resolve_variables()
    TEST(fails("error: Bad syntax tree: resolve_variables() has not been run\n"));
    resolve_variables(ast.current);
    analysis_check_prog(ast.current);

    ast_symbol* symbol = ast.current->analysis.symbols.first;
    TEST(symbol && equals_rz(symbol->key->text, "A") && symbol->uses == 2);
    ++symbol->uses;
    TEST(fails("10 A=A\n   ^\nprog.bas:10: error: Bad syntax tree: A is used 2 times and "
               "defined 0, but says 3 and 0\n"));
    --symbol->uses;

    ast_expr* second = ast.current->lines.items[0]->stmts.first->param.items[1];
    second->analysis.symbol = NULL;
    TEST(fails("10 A=A\n     ^\nprog.bas:10: error: Bad syntax tree: A does not have its "
               "own symbol\n"));
    second->analysis.symbol = symbol;

    ast_symbol* fn = symbol->next;
    TEST(fn && equals_rz(fn->key->text, "FN F") && fn->definitions == 1);
    fn->definitions = 0;
    TEST(fails("20 DEF FN F(X)=X\n          ^\nprog.bas:20: error: Bad syntax tree: FN F is used "
               "1 times and defined 1, but says 1 and 0\n"));
    fn->definitions = 1;

    fn->index = 0;
    TEST(fails("20 DEF FN F(X)=X\n          ^\nprog.bas:20: error: Bad syntax tree: the symbol "
               "FN F is not number 1 of the list\n"));
    fn->index = 1;
    analysis_check_prog(ast.current);

    ast_free_prog(ast.current);
    ast.current = NULL;
}


// Tests of check.c
void test_check(void)
{
    cbuf_init(&written, 0);
    msg_capture(&written);
    test_bad_symbols();
    msg_release();
    cbuf_free(&written);
}
