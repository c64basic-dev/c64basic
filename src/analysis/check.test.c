#include <analysis/cfg.h>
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
    build_cfg(ast.current);

    // Before resolve_variables()
    TEST(fails("error: Bad syntax tree: resolve_variables() has not been run\n"));
    resolve_variables(ast.current, false);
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


// The first DIM of an array, and a symbol without a first use, are checked
static void test_bad_dim(void)
{
    ast.current = ast_new_prog(ustr_get_z("PROG"), ustr_get_z("prog.bas"));
    parse_lines("10 DIM A(1)\n20 DIM A(2):B(1)=0\n", NULL);
    resolve_lines(ast.current);
    collect_data(ast.current);
    build_cfg(ast.current);
    resolve_variables(ast.current, false);
    analysis_check_prog(ast.current);

    ast_symbol* a = ast.current->analysis.symbols.first;
    const ast_expr* first = a->dim;
    TEST(first && first == a->first_use);
    a->dim = ast.current->lines.items[1]->stmts.first->param.items[0];
    TEST(fails("10 DIM A(1)\n       ^\nprog.bas:10: error: Bad syntax tree: the first DIM of "
               "A( is here, but its symbol says otherwise\n"));
    a->dim = NULL;
    TEST(fails("10 DIM A(1)\n       ^\nprog.bas:10: error: Bad syntax tree: the first DIM of "
               "A( is here, but its symbol says otherwise\n"));
    a->dim = first;

    ast_symbol* b = a->next;
    TEST(b && !b->dim);
    b->dim = b->first_use;
    TEST(fails("20 DIM A(2):B(1)=0\n            ^\nprog.bas:20: error: Bad syntax tree: B( is "
               "in no DIM, but its symbol says it is\n"));
    b->dim = NULL;

    const ast_expr* use = b->first_use;
    b->first_use = NULL;
    TEST(fails("error: Bad syntax tree: the symbol B( has no first use\n"));
    b->first_use = use;
    analysis_check_prog(ast.current);

    ast_free_prog(ast.current);
    ast.current = NULL;
}


// Basic blocks and edges that do not agree with the program are found
static void test_bad_cfg(void)
{
    ast.current = ast_new_prog(ustr_get_z("PROG"), ustr_get_z("prog.bas"));
    parse_lines("10 FOR I=1 TO 2:PRINT I\n20 NEXT I:GOTO 10\n", NULL);
    resolve_lines(ast.current);
    collect_data(ast.current);
    resolve_variables(ast.current, false);

    // Before build_cfg()
    TEST(fails("error: Bad syntax tree: build_cfg() has not been run\n"));
    build_cfg(ast.current);
    analysis_check_prog(ast.current);

    ast_cfg* cfg = &ast.current->analysis.cfg;
    TEST(cfg->count == 3);
    ast_basic_block* b0 = cfg->blocks[0];
    ast_basic_block* b1 = cfg->blocks[1];
    ast_basic_block* b2 = cfg->blocks[2];

    ++b1->predecessors;
    TEST(fails("10 FOR I=1 TO 2:PRINT I\n                ^\nprog.bas:10: error: Bad syntax tree: "
               "block B1 has 1 edges to it, but says 2\n"));
    --b1->predecessors;

    ast_edge* fall = &b0->edges[0];
    TEST(fall->kind == edge_fall && fall->target == b1);
    fall->target = b2;
    TEST(fails("10 FOR I=1 TO 2:PRINT I\n   ^\nprog.bas:10: error: Bad syntax tree: edge fall "
               "of block B0 does not go to the next block\n"));
    fall->target = NULL;
    TEST(fails("10 FOR I=1 TO 2:PRINT I\n   ^\nprog.bas:10: error: Bad syntax tree: edge fall "
               "of block B0 has no target\n"));
    fall->target = b1;

    ast_edge* go = &b2->edges[0];
    TEST(go->kind == edge_goto && go->target == b0);
    go->target = b1;
    ++b1->predecessors;
    --b0->predecessors;
    TEST(fails("20 NEXT I:GOTO 10\n          ^\nprog.bas:20: error: Bad syntax tree: edge goto of "
               "block B2 does not go to the beginning of a line\n"));
    go->target = b0;
    --b1->predecessors;
    ++b0->predecessors;

    ast_stmt* print = b1->stmts[0];
    print->analysis.block = b0;
    TEST(fails("10 FOR I=1 TO 2:PRINT I\n                ^\nprog.bas:10: error: Bad syntax tree: "
               "the statement is in block B1, but says otherwise\n"));
    print->analysis.block = b1;

    const ast_stmt* point = b1->return_point_of;
    TEST(point && point->tag == s_FOR);
    b1->return_point_of = NULL;
    TEST(fails("10 FOR I=1 TO 2:PRINT I\n                ^\nprog.bas:10: error: Bad syntax tree: "
               "block B1 does not have the return point it should\n"));
    b1->return_point_of = point;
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
    test_bad_dim();
    test_bad_cfg();
    msg_release();
    cbuf_free(&written);
}
