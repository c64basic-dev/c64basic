#include <ast/resolve.h>
#include <ast/check.h>
#include <ast/expr.h>
#include <ast/init.h>
#include <ast/line.h>
#include <ast/prog.h>
#include <ast/stmt.h>
#include <ast/types.h>
#include <common.h>
#include <runtime.h>
#include <testing.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "test_ast.h"


// Messages are written here during the tests
static char_buffer written;


// Where ast.region and ast.line were before begin_line()
static mem_region* saved_region;
static ast_line* saved_line;


// Start a self-contained line, which gets the nodes until end_line()
static ast_line* begin_line(line_number lineno, const char* source)
{
    saved_region = ast.region;
    saved_line = ast.line;
    ast_line* line = ast_new_line(NULL, source);
    line->lineno = lineno;
    ast.region = line->region;
    ast.line = line;
    return line;
}


// Stop adding nodes to the line from begin_line()
static void end_line(void)
{
    ast.region = saved_region;
    ast.line = saved_line;
}


// A numeric literal with an integer value at 'pos'
static ast_expr* num(integer value, size_t pos)
{
    ast_expr* expr = ast_new_expr(e_number, r_number);
    expr->source_pos = pos;
    ast_known_number* number = &expr->known.number;
    number->got_value = true;
    number->value = (floating)value;
    number->int_val.good = true;
    number->int_val.got_value = true;
    number->int_val.value = value;
    number->int_val.min_value = value;
    number->int_val.max_value = value;
    return expr;
}


// A string literal at 'pos'
static ast_expr* str(const char* text, size_t pos)
{
    ast_expr* expr = ast_new_expr(e_string, r_string);
    expr->source_pos = pos;
    ast_known_string* string = &expr->known.string;
    string->got_value = true;
    string->value = range_z(text);
    string->min_units = string->max_units = strlen(text);
    string->min_codes = string->max_codes = strlen(text);
    return expr;
}


// A variable at 'pos'
static ast_expr* var(const char* name, varref_type type, size_t pos)
{
    bool is_string = type == v_string || type == v_string_array;
    ast_expr* expr = ast_new_expr(e_varref, is_string ? r_string : r_number);
    expr->source_pos = pos;
    expr->src.varref.used_name = ustr_get_z(name);
    expr->src.varref.normalized = ustr_get_z(name);
    expr->src.varref.type = type;
    expr->src.varref.key = ast_varref_key(&expr->src.varref);
    return expr;
}


// A line number at 'pos'
static ast_expr* lineno(line_number number, size_t pos)
{
    ast_expr* expr = ast_new_lineno(number);
    expr->source_pos = pos;
    return expr;
}


// A node with one or two sub-expressions, the second may be NULL
static ast_expr* node(expr_tag tag, result_type result, size_t pos, ast_expr* first,
                      ast_expr* second)
{
    ast_expr* expr = ast_new_expr(tag, result);
    expr->source_pos = pos;
    ast_add_expr(&expr->arguments, first);
    if (second) {
        ast_add_expr(&expr->arguments, second);
    }
    return expr;
}


// A statement at 'pos' with up to three parameters, added to 'list'
static ast_stmt* add(ast_stmt_list* list, stmt_tag tag, size_t pos,
                          ast_expr* first, ast_expr* second, ast_expr* third)
{
    ast_stmt* stmt = ast_new_stmt(tag);
    stmt->source_pos = pos;
    ast_expr* params[3] = { first, second, third };
    for (size_t i = 0; i < 3 && params[i]; ++i) {
        ast_add_expr(&stmt->param, params[i]);
    }
    ast_add_stmt(list, stmt);
    return stmt;
}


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
    ast_line* line = begin_line(NO_LINE_NUMBER, "PRINT A$;\"X\":INPUT \"N\";A:INPUT B,C");
    ast_stmt* print = add(&line->stmts, s_PRINT, 0, var("A", v_string, 6), NULL, NULL);
    ast_add_expr(&print->param, ast_new_expr(e_semicolon, r_undefined));
    ast_add_expr(&print->param, str("X", 9));
    add(&line->stmts, s_INPUT, 13, str("N", 19), var("A", v_float, 23), NULL);
    add(&line->stmts, s_INPUT, 25, var("B", v_float, 31), var("C", v_float, 33), NULL);
    end_line();
    ast_check_line(line);
    ast_free_line(line);

    line = begin_line(10, "10 FOR I=1 TO 9:DEF FNF(X)=X+1:A(I)=-I:IF A$=\"\" THEN 10");
    add(&line->stmts, s_FOR, 3, var("I", v_float, 7), num(1, 9), num(9, 14));
    ast_expr* fn = ast_new_expr(e_FN, r_number);
    fn->source_pos = 20;
    fn->src.varref = var("F", v_FN, 22)->src.varref;
    ast_add_expr(&fn->arguments, var("X", v_float, 24));
    add(&line->stmts, s_DEF, 16, fn,
        node(e_add, r_number, 27, var("X", v_float, 27), num(1, 29)), NULL);
    ast_expr* element = var("A", v_float_array, 31);
    ast_add_expr(&element->arguments, var("I", v_float, 33));
    add(&line->stmts, s_LET, 31, element,
        node(e_unary_minus, r_number, 36, var("I", v_float, 37), NULL), NULL);
    ast_stmt* stmt = add(&line->stmts, s_IF, 39,
        node(e_eq, r_number, 42, var("A", v_string, 42), str("", 45)), NULL, NULL);
    add(&stmt->src.body, s_GOTO, 53, lineno(10, 53), NULL, NULL);
    end_line();
    ast_check_line(line);
    ast_free_line(line);
}


// Parameters and arguments that do not match their description
static void test_parameters(void)
{
    ast_line* line = begin_line(NO_LINE_NUMBER, "GOTO A");
    add(&line->stmts, s_GOTO, 0, var("A", v_float, 5), NULL, NULL);
    end_line();
    TEST(line_fails(line,
        "     ^\nerror: Bad syntax tree: parameter 1 of GOTO must be a line number, not varref\n"));

    line = begin_line(NO_LINE_NUMBER, "GOTO");
    add(&line->stmts, s_GOTO, 0, NULL, NULL, NULL);
    end_line();
    TEST(line_fails(line,
        "^\nerror: Bad syntax tree: GOTO has 0 parameters, but needs one more, a line number\n"));

    line = begin_line(NO_LINE_NUMBER, "POKE 1,2,3");
    add(&line->stmts, s_POKE, 0, num(1, 5), num(2, 7), num(3, 9));
    end_line();
    TEST(line_fails(line,
        "         ^\nerror: Bad syntax tree: parameter 3 of POKE is one too many: number\n"));

    line = begin_line(NO_LINE_NUMBER, "A=\"X\"");
    add(&line->stmts, s_LET, 0, var("A", v_float, 0), str("X", 2), NULL);
    end_line();
    TEST(line_fails(line,
        "  ^\nerror: Bad syntax tree: parameter 2 of LET must be of the same type as the "
        "one before, not string\n"));

    // Of the alternatives, the one that matches the most is reported
    line = begin_line(NO_LINE_NUMBER, "INPUT \"N\";5");
    add(&line->stmts, s_INPUT, 0, str("N", 6), num(5, 10), NULL);
    end_line();
    TEST(line_fails(line,
        "          ^\nerror: Bad syntax tree: parameter 2 of INPUT must be a variable, not number\n"));

    // Optional parameters may only be left out at the end
    line = begin_line(NO_LINE_NUMBER, "OPEN 1,\"X\"");
    add(&line->stmts, s_OPEN, 0, num(1, 5), str("X", 7), NULL);
    end_line();
    TEST(line_fails(line,
        "       ^\nerror: Bad syntax tree: parameter 2 of OPEN must be a number, not string\n"));

    line = begin_line(NO_LINE_NUMBER, "PRINT 1+\"X\"");
    add(&line->stmts, s_PRINT, 0,
        node(e_add, r_number, 6, num(1, 6), str("X", 8)), NULL, NULL);
    end_line();
    TEST(line_fails(line,
        "        ^\nerror: Bad syntax tree: argument 2 of add must be a number, not string\n"));

    line = begin_line(NO_LINE_NUMBER, "DEF FNF(X%)=1");
    ast_expr* fn = ast_new_expr(e_FN, r_number);
    fn->source_pos = 4;
    fn->src.varref = var("F", v_FN, 6)->src.varref;
    ast_add_expr(&fn->arguments, var("X", v_integer, 8));
    add(&line->stmts, s_DEF, 0, fn, num(1, 12), NULL);
    end_line();
    TEST(line_fails(line,
        "    ^\nerror: Bad syntax tree: parameter 1 of DEF must be FN with a simple floating "
        "point variable as parameter, not FN\n"));
}


// Bad nodes
static void test_nodes(void)
{
    ast_line* line = begin_line(NO_LINE_NUMBER, "PRINT A");
    add(&line->stmts, s_PRINT, 0, var("A", v_float_array, 6), NULL, NULL);
    end_line();
    TEST(line_fails(line, "      ^\nerror: Bad syntax tree: an array has no indices\n"));

    line = begin_line(NO_LINE_NUMBER, "PRINT 1");
    ast_expr* expr = num(1, 6);
    expr->known.number.got_value = false;
    add(&line->stmts, s_PRINT, 0, expr, NULL, NULL);
    end_line();
    TEST(line_fails(line, "      ^\nerror: Bad syntax tree: a literal number has no value\n"));

    line = begin_line(NO_LINE_NUMBER, "PRINT 1");
    expr = num(1, 6);
    expr->known.number.int_val.min_value = 2;
    add(&line->stmts, s_PRINT, 0, expr, NULL, NULL);
    end_line();
    TEST(line_fails(line, "      ^\nerror: Bad syntax tree: the integer range 2 to 1 is empty\n"));

    line = begin_line(NO_LINE_NUMBER, "PRINT 1+2");
    add(&line->stmts, s_PRINT, 0,
        node(e_add, r_string, 6, num(1, 6), num(2, 8)), NULL, NULL);
    end_line();
    TEST(line_fails(line,
        "      ^\nerror: Bad syntax tree: add has the type string, not number\n"));

    line = begin_line(NO_LINE_NUMBER, "PRINT 1");
    expr = num(1, 6);
    expr->tag = e_end_of_values;
    add(&line->stmts, s_PRINT, 0, expr, NULL, NULL);
    end_line();
    char expect[100];
    snprintf(expect, sizeof(expect), "      ^\nerror: Bad syntax tree: an expression has the bad tag %d\n",
        (int)e_end_of_values);
    TEST(line_fails(line, expect));

    ast_line* other = begin_line(NO_LINE_NUMBER, "1");
    expr = num(1, 6);
    end_line();
    line = begin_line(NO_LINE_NUMBER, "PRINT 1");
    add(&line->stmts, s_PRINT, 0, expr, NULL, NULL);
    end_line();
    TEST(line_fails(line, "      ^\nerror: Bad syntax tree: number belongs to another line\n"));
    ast_free_line(other);

    line = begin_line(NO_LINE_NUMBER, "END");
    add(&line->stmts, s_END, 0, NULL, NULL, NULL);
    ++line->stmts.count;
    end_line();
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
    ast_line* line = begin_line(10, "10 GOSUB 20");
    add(&line->stmts, s_GOSUB, 3, lineno(20, 9), NULL, NULL);
    end_line();
    ast_prog_append(line);
    line = begin_line(20, "20 DATA 1");
    ast_stmt* stmt = add(&line->stmts, s_DATA, 3, NULL, NULL, NULL);
    ast_data_item* item = ast_add_data_item(&stmt->src.data);
    item->text = range_z("1");
    item->codes = 1;
    end_line();
    ast_prog_append(line);
    line = begin_line(30, "30 A=A");
    add(&line->stmts, s_LET, 3, var("A", v_float, 3), var("A", v_float, 5), NULL);
    end_line();
    ast_prog_append(line);
}


// Whole programs, and the results of analysis
static void test_whole_prog(void)
{
    build_prog();
    ast_prog* prog = ast.current;
    ast_check_prog(prog, false);
    resolve_lines();
    collect_data();
    ast_check_prog(prog, true);

    ast_line** lines = prog->lines.array;
    ++lines[1]->analysis.references;
    TEST(fails(NULL, prog, true,
        "20 DATA 1\n^\nprog.bas:20: error: Bad syntax tree: the line is jumped to 1 times, but says 2\n"));
    --lines[1]->analysis.references;

    lines[0]->stmts.first->param.elements[0]->analysis.target = lines[0];
    TEST(fails(NULL, prog, true,
        "10 GOSUB 20\n         ^\nprog.bas:10: error: Bad syntax tree: the target of line number 20 is wrong\n"));
    lines[0]->stmts.first->param.elements[0]->analysis.target = lines[1];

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
