#include <ast/check.h>
#include <ast/expr.h>
#include <ast/init.h>
#include <ast/line.h>
#include <ast/prog.h>
#include <ast/resolve.h>
#include <ast/stmt.h>
#include <ast/types.h>
#include <common.h>
#include <runtime.h>
#include <testing.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include "test_ast.h"


// Messages are written here during the tests
static char_buffer written;


// Check 'line', or 'prog' if not NULL, which must fail, and test that
// exactly 'expect' is written. As in the editor, only '^' is written under a
// line checked alone, but a line of a program is written too
static bool fails(const ast_line* line, const ast_prog* prog, bool analysis,
                  const char* expect)
{
    cbuf_clear(&written);
    jmp_buf here;
    jmp_buf* outer = common.on_error;
    common.on_error = &here;
    common.interactive = true;
    bool failed = false;
    if (setjmp(here) == 0) {
        if (prog) {
            ast_check_prog(prog, analysis);
        } else {
            ast_check_line(line);
        }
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


// Check that 'line' fails with 'expect', and free it
static bool line_fails(ast_line* line, const char* expect)
{
    bool ok = fails(line, NULL, false, expect);
    ast_free_line(line);
    return ok;
}


// Trees as the parser builds them pass
static void test_good(void)
{
    ast_line* line = build_line(NO_LINE_NUMBER, "PRINT A$;\"X\":INPUT \"N\";A:INPUT B,C");
    ast_stmt* print = build_stmt(&line->stmts, s_PRINT, 0, build_var("A", v_string, 6), NULL, NULL);
    ast_add_expr(&print->param, ast_new_expr(e_semicolon, r_undefined));
    ast_add_expr(&print->param, build_str("X", 9));
    build_stmt(&line->stmts, s_INPUT, 13, build_str("N", 19), build_var("A", v_float, 23), NULL);
    build_stmt(&line->stmts, s_INPUT, 25, build_var("B", v_float, 31), build_var("C", v_float, 33), NULL);
    ast_end_line();
    ast_check_line(line);
    ast_free_line(line);

    line = build_line(10, "10 FOR I=1 TO 9:DEF FNF(X)=X+1:A(I)=-I:IF A$=\"\" THEN 10");
    build_stmt(&line->stmts, s_FOR, 3, build_var("I", v_float, 7), build_num(1, 9), build_num(9, 14));
    ast_expr* fn = build_var("F", v_FN, 20);
    ast_add_expr(&fn->arguments, build_var("X", v_float, 24));
    build_stmt(&line->stmts, s_DEF, 16, fn,
        build_node(e_add, r_number, 27, build_var("X", v_float, 27), build_num(1, 29)), NULL);
    ast_expr* element = build_var("A", v_float_array, 31);
    ast_add_expr(&element->arguments, build_var("I", v_float, 33));
    build_stmt(&line->stmts, s_LET, 31, element,
        build_node(e_unary_minus, r_number, 36, build_var("I", v_float, 37), NULL), NULL);
    ast_stmt* stmt = build_stmt(&line->stmts, s_IF, 39,
        build_node(e_eq, r_number, 42, build_var("A", v_string, 42), build_str("", 45)), NULL, NULL);
    build_stmt(&stmt->src.body, s_GOTO, 53, build_lineno(10, 53), NULL, NULL);
    ast_end_line();
    ast_check_line(line);
    ast_free_line(line);
}


// Parameters and arguments that do not match their description
static void test_parameters(void)
{
    ast_line* line = build_line(NO_LINE_NUMBER, "GOTO A");
    build_stmt(&line->stmts, s_GOTO, 0, build_var("A", v_float, 5), NULL, NULL);
    ast_end_line();
    TEST(line_fails(line,
        "     ^\nerror: Bad syntax tree: parameter 1 of GOTO must be a line number, not varref\n"));

    line = build_line(NO_LINE_NUMBER, "GOTO");
    build_stmt(&line->stmts, s_GOTO, 0, NULL, NULL, NULL);
    ast_end_line();
    TEST(line_fails(line,
        "^\nerror: Bad syntax tree: GOTO has 0 parameters, but needs one more, a line number\n"));

    line = build_line(NO_LINE_NUMBER, "POKE 1,2,3");
    build_stmt(&line->stmts, s_POKE, 0, build_num(1, 5), build_num(2, 7), build_num(3, 9));
    ast_end_line();
    TEST(line_fails(line,
        "         ^\nerror: Bad syntax tree: parameter 3 of POKE is one too many: number\n"));

    line = build_line(NO_LINE_NUMBER, "A=\"X\"");
    build_stmt(&line->stmts, s_LET, 0, build_var("A", v_float, 0), build_str("X", 2), NULL);
    ast_end_line();
    TEST(line_fails(line,
        "  ^\nerror: Bad syntax tree: parameter 2 of LET must be of the same type as the "
        "one before, not string\n"));

    // Of the alternatives, the one that matches the most is reported
    line = build_line(NO_LINE_NUMBER, "INPUT \"N\";5");
    build_stmt(&line->stmts, s_INPUT, 0, build_str("N", 6), build_num(5, 10), NULL);
    ast_end_line();
    TEST(line_fails(line,
        "          ^\nerror: Bad syntax tree: parameter 2 of INPUT must be a variable, not number\n"));

    // Optional parameters may only be left out at the end
    line = build_line(NO_LINE_NUMBER, "OPEN 1,\"X\"");
    build_stmt(&line->stmts, s_OPEN, 0, build_num(1, 5), build_str("X", 7), NULL);
    ast_end_line();
    TEST(line_fails(line,
        "       ^\nerror: Bad syntax tree: parameter 2 of OPEN must be a number, not string\n"));

    line = build_line(NO_LINE_NUMBER, "PRINT 1+\"X\"");
    build_stmt(&line->stmts, s_PRINT, 0,
        build_node(e_add, r_number, 6, build_num(1, 6), build_str("X", 8)), NULL, NULL);
    ast_end_line();
    TEST(line_fails(line,
        "        ^\nerror: Bad syntax tree: argument 2 of add must be a number, not string\n"));

    line = build_line(NO_LINE_NUMBER, "DEF FNF(X%)=1");
    ast_expr* fn = build_var("F", v_FN, 4);
    ast_add_expr(&fn->arguments, build_var("X", v_integer, 8));
    build_stmt(&line->stmts, s_DEF, 0, fn, build_num(1, 12), NULL);
    ast_end_line();
    TEST(line_fails(line,
        "    ^\nerror: Bad syntax tree: parameter 1 of DEF must be FN with a simple floating "
        "point variable as parameter, not FN\n"));
}


// Bad nodes
static void test_nodes(void)
{
    ast_line* line = build_line(NO_LINE_NUMBER, "PRINT A");
    build_stmt(&line->stmts, s_PRINT, 0, build_var("A", v_float_array, 6), NULL, NULL);
    ast_end_line();
    TEST(line_fails(line, "      ^\nerror: Bad syntax tree: an array has no indices\n"));

    line = build_line(NO_LINE_NUMBER, "PRINT 1");
    ast_expr* expr = build_num(1, 6);
    expr->known.number.got_value = false;
    build_stmt(&line->stmts, s_PRINT, 0, expr, NULL, NULL);
    ast_end_line();
    TEST(line_fails(line, "      ^\nerror: Bad syntax tree: a literal number has no value\n"));

    line = build_line(NO_LINE_NUMBER, "PRINT 1");
    expr = build_num(1, 6);
    expr->known.number.int_val.min_value = 2;
    build_stmt(&line->stmts, s_PRINT, 0, expr, NULL, NULL);
    ast_end_line();
    TEST(line_fails(line, "      ^\nerror: Bad syntax tree: the integer range 2 to 1 is empty\n"));

    line = build_line(NO_LINE_NUMBER, "PRINT 1+2");
    build_stmt(&line->stmts, s_PRINT, 0,
        build_node(e_add, r_string, 6, build_num(1, 6), build_num(2, 8)), NULL, NULL);
    ast_end_line();
    TEST(line_fails(line,
        "      ^\nerror: Bad syntax tree: add has the type string, not number\n"));

    line = build_line(NO_LINE_NUMBER, "PRINT 1");
    expr = build_num(1, 6);
    expr->tag = e_end_of_values;
    build_stmt(&line->stmts, s_PRINT, 0, expr, NULL, NULL);
    ast_end_line();
    char expect[100];
    snprintf(expect, sizeof(expect), "      ^\nerror: Bad syntax tree: an expression has the bad tag %d\n",
        (int)e_end_of_values);
    TEST(line_fails(line, expect));

    ast_line* other = build_line(NO_LINE_NUMBER, "1");
    expr = build_num(1, 6);
    ast_end_line();
    line = build_line(NO_LINE_NUMBER, "PRINT 1");
    build_stmt(&line->stmts, s_PRINT, 0, expr, NULL, NULL);
    ast_end_line();
    TEST(line_fails(line, "      ^\nerror: Bad syntax tree: number belongs to another line\n"));
    ast_free_line(other);

    line = build_line(NO_LINE_NUMBER, "END");
    build_stmt(&line->stmts, s_END, 0, NULL, NULL, NULL);
    ++line->stmts.count;
    ast_end_line();
    TEST(line_fails(line,
        "^\nerror: Bad syntax tree: a list of statements says it has 2, but has 1\n"));
}


// Builds this program in ast.current, with each line self-contained:
//   10 GOSUB 20
//   20 DATA 1
//   30 A=A
static void build_prog(void)
{
    ast.current = ast_new_prog(ustr_get_z("PROG"), ustr_get_z("prog.bas"));
    ast_line* line = build_line(10, "10 GOSUB 20");
    build_stmt(&line->stmts, s_GOSUB, 3, build_lineno(20, 9), NULL, NULL);
    ast_end_line();
    ast_prog_append(line);
    line = build_line(20, "20 DATA 1");
    ast_stmt* stmt = build_stmt(&line->stmts, s_DATA, 3, NULL, NULL, NULL);
    ast_data_item* item = ast_add_data_item(&stmt->src.data);
    item->text = range_z("1");
    item->codes = 1;
    ast_end_line();
    ast_prog_append(line);
    line = build_line(30, "30 A=A");
    build_stmt(&line->stmts, s_LET, 3, build_var("A", v_float, 3), build_var("A", v_float, 5), NULL);
    ast_end_line();
    ast_prog_append(line);
}


// Whole programs, and the results of analysis
static void test_whole_prog(void)
{
    build_prog();
    ast_prog* prog = ast.current;
    ast_check_prog(prog, false);
    resolve_lines(ast.current);
    collect_data(ast.current);
    ast_check_prog(prog, true);

    ast_line** lines = prog->lines.items;
    ++lines[1]->analysis.references;
    TEST(fails(NULL, prog, true,
        "20 DATA 1\n^\nprog.bas:20: error: Bad syntax tree: the line is jumped to 1 times, but says 2\n"));
    --lines[1]->analysis.references;

    lines[0]->stmts.first->param.items[0]->analysis.target = lines[0];
    TEST(fails(NULL, prog, true,
        "10 GOSUB 20\n         ^\nprog.bas:10: error: Bad syntax tree: the target of line number 20 is wrong\n"));
    lines[0]->stmts.first->param.items[0]->analysis.target = lines[1];

    prog->analysis.data.count = 0;
    TEST(fails(NULL, prog, true,
        "20 DATA 1\n   ^\nprog.bas:20: error: Bad syntax tree: item 1 of DATA is not number 1 of the program\n"));
    prog->analysis.data.count = 1;
    ast_check_prog(prog, true);

    ast_line* swap = lines[0];
    lines[0] = lines[1];
    lines[1] = swap;
    TEST(fails(NULL, prog, false,
        "10 GOSUB 20\n^\nprog.bas:10: error: Bad syntax tree: line 10 comes after line 20\n"));
    lines[1] = lines[0];
    lines[0] = swap;

    ast_free_prog(prog);
    ast.current = NULL;
}


// Tests of check.c
void test_check(void)
{
    cbuf_init(&written, 0);
    msg_capture(&written);

    test_good();
    test_parameters();
    test_nodes();
    test_whole_prog();

    msg_release();
    cbuf_free(&written);
}
