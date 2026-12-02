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
#include <stdbool.h>
#include <stddef.h>
#include "test_ast.h"


// Messages are written here during the tests
static char_buffer written;


// The line being built, and where ast.region and ast.line were before
static ast_line* building;
static mem_region* saved_region;
static ast_line* saved_line;


// Start building a line, which gets nodes until end_line()
static void begin_line(line_number lineno, const char* source)
{
    saved_region = ast.region;
    saved_line = ast.line;
    building = ast_new_line(NULL, source);
    building->lineno = lineno;
    ast.region = building->region;
    ast.line = building;
}


// Add the line being built to ast.current
static void end_line(void)
{
    ast.region = saved_region;
    ast.line = saved_line;
    ast_prog_append(building);
}


// A statement with line numbers as parameters, the first at 'source_pos',
// added to 'list'
static ast_stmt* add_jump(ast_stmt_list* list, stmt_tag tag,
                               size_t source_pos, line_number first, line_number second)
{
    ast_stmt* stmt = ast_new_stmt(tag);
    ast_expr* expr = ast_new_lineno(first);
    expr->source_pos = source_pos;
    ast_add_expr(&stmt->param, expr);
    if (second != NO_LINE_NUMBER) {
        ast_add_expr(&stmt->param, ast_new_lineno(second));
    }
    ast_add_stmt(list, stmt);
    return stmt;
}


// DATA with one item, 'text', added to 'list'
static void add_data(ast_stmt_list* list, const char* text)
{
    ast_stmt* stmt = ast_new_stmt(s_DATA);
    ast_data_item* item = ast_add_data_item(&stmt->src.data);
    item->text = range_z(text);
    item->codes = item->text.len;
    ast_add_stmt(list, stmt);
}


// Builds this program in ast.current:
//   10 GOTO 30
//   20 IF X THEN GOSUB 10: DATA A
//   30 GOTO 40: DATA B
//   50 LIST 10-99: RUN 70: DATA C
//   60 GOSUB 10
static void build_prog(void)
{
    ast.current = ast_new_prog(ustr_get_z("PROG"), ustr_get_z("prog.bas"));

    begin_line(10, "10 GOTO 30");
    add_jump(&building->stmts, s_GOTO, 8, 30, NO_LINE_NUMBER);
    end_line();

    begin_line(20, "20 IF X THEN GOSUB 10: DATA A");
    ast_stmt* stmt = ast_new_stmt(s_IF);
    stmt->source_pos = 3;
    ast_expr* condition = ast_new_expr(e_varref, r_number);
    condition->source_pos = 6;
    condition->src.varref.used_name = ustr_get_z("X");
    condition->src.varref.normalized = ustr_get_z("X");
    condition->src.varref.type = v_float;
    condition->src.varref.key = ast_varref_key(&condition->src.varref);
    ast_add_expr(&stmt->param, condition);
    ast_add_stmt(&building->stmts, stmt);
    add_jump(&stmt->src.body, s_GOSUB, 19, 10, NO_LINE_NUMBER);
    add_data(&stmt->src.body, "A");
    end_line();

    begin_line(30, "30 GOTO 40: DATA B");
    add_jump(&building->stmts, s_GOTO, 8, 40, NO_LINE_NUMBER);
    add_data(&building->stmts, "B");
    end_line();

    begin_line(50, "50 LIST 10-99: RUN 70: DATA C");
    add_jump(&building->stmts, s_LIST, 8, 10, 99);
    add_jump(&building->stmts, s_RUN, 19, 70, NO_LINE_NUMBER);
    add_data(&building->stmts, "C");
    end_line();

    begin_line(60, "60 GOSUB 10");
    add_jump(&building->stmts, s_GOSUB, 9, 10, NO_LINE_NUMBER);
    end_line();
}


// First parameter of the first statement of a list
static const ast_expr* first_param(const ast_stmt_list* list)
{
    return list->first->param.elements[0];
}


// Lines are resolved, and missing ones give a warning; LIST is left alone
static void test_resolve_lines(void)
{
    build_prog();
    ast_line** lines = ast.current->lines.array;

    cbuf_clear(&written);
    resolve_lines();
    TEST(equals_zz(cbuf_getz(&written),
        "30 GOTO 40: DATA B\n"
        "        ^\n"
        "prog.bas:30: warning: Line 40 does not exist\n"
        "50 LIST 10-99: RUN 70: DATA C\n"
        "                   ^\n"
        "prog.bas:50: warning: Line 70 does not exist\n"));

    for (size_t i = 0; i < ast.current->lines.size; ++i) {
        TEST(lines[i]->analysis.owner == ast.current);
        TEST(lines[i]->analysis.index == i);
    }
    TEST(first_param(&lines[0]->stmts)->analysis.target == lines[2]);
    TEST(first_param(&lines[1]->stmts.first->src.body)->analysis.target == lines[0]);
    TEST(first_param(&lines[2]->stmts)->analysis.target == NULL);
    TEST(first_param(&lines[3]->stmts)->analysis.target == NULL);         // LIST
    TEST(lines[3]->stmts.first->next->param.elements[0]->analysis.target == NULL);
    TEST(lines[0]->analysis.references == 2);
    TEST(lines[1]->analysis.references == 0);
    TEST(lines[2]->analysis.references == 1);

    ast_free_prog(ast.current);
    ast.current = NULL;
}


// A second run starts afresh, and the result passes ast_check_prog()
static void test_resolve_again(void)
{
    build_prog();
    resolve_lines();
    resolve_lines();
    TEST(ast.current->lines.array[0]->analysis.references == 2);
    collect_data();
    ast_check_prog(ast.current, true);
    ast_free_prog(ast.current);
    ast.current = NULL;
}


// DATA items are collected in program order, also from the body of IF
static void test_collect_data(void)
{
    build_prog();
    ast_line** lines = ast.current->lines.array;

    collect_data();
    collect_data();     // A second run starts afresh
    const ast_data_ref* refs = ast.current->analysis.data.refs;
    TEST(ast.current->analysis.data.count == 3);
    TEST(equals_rz(refs[0].item->text, "A") && refs[0].line == lines[1]);
    TEST(equals_rz(refs[1].item->text, "B") && refs[1].line == lines[2]);
    TEST(equals_rz(refs[2].item->text, "C") && refs[2].line == lines[3]);

    ast_free_prog(ast.current);
    ast.current = NULL;
}


// Tests of analysis.c
void test_resolve(void)
{
    cbuf_init(&written, 0);
    msg_capture(&written);

    test_resolve_lines();
    test_resolve_again();
    test_collect_data();

    msg_release();
    cbuf_free(&written);
}
