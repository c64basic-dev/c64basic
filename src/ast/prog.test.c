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
#include "test_ast.h"


// Messages are written here during the tests
static char_buffer written;


// A self-contained line with a line number and 'stmts' statements of
// no particular kind
static ast_line* new_line(line_number lineno, size_t stmts, const char* source)
{
    mem_region* saved_region = ast.region;
    ast_line* saved_line = ast.line;
    ast_line* line = ast_new_line(NULL, source);
    line->lineno = lineno;
    ast.region = line->region;
    ast.line = line;
    for (size_t i = 0; i < stmts; ++i) {
        ast_add_stmt(&line->stmts, ast_new_stmt(s_nop));
    }
    ast.region = saved_region;
    ast.line = saved_line;
    return line;
}


// Test if ast.current has exactly the line numbers in 'expect', ended by
// NO_LINE_NUMBER, and the lines have 'stmts' statements each
static bool lines_are(const line_number* expect, const size_t* stmts)
{
    const ast_prog* prog = ast.current;
    size_t i = 0;
    for (; expect[i] != NO_LINE_NUMBER; ++i) {
        if (i >= prog->lines.size
         || prog->lines.array[i]->lineno != expect[i]
         || prog->lines.array[i]->stmts.count != stmts[i]) {
            return false;
        }
    }
    return i == prog->lines.size;
}


// Lines typed in are inserted in order, replaced and deleted
static void test_modify(void)
{
    ast.current = ast_new_prog(ustr_get_z("PROG"), ustr_get_z("prog.bas"));

    ast_prog_modify(new_line(30, 1, "30 X"));
    ast_prog_modify(new_line(10, 1, "10 X"));
    ast_prog_modify(new_line(20, 1, "20 X"));
    {
        line_number expect[] = { 10, 20, 30, NO_LINE_NUMBER };
        size_t stmts[] = { 1, 1, 1 };
        TEST(lines_are(expect, stmts));
    }

    // Replaced by a line with two statements
    ast_prog_modify(new_line(20, 2, "20 X:X"));
    {
        line_number expect[] = { 10, 20, 30, NO_LINE_NUMBER };
        size_t stmts[] = { 1, 2, 1 };
        TEST(lines_are(expect, stmts));
    }

    // A line number alone deletes the line, or does nothing if there is none
    ast_prog_modify(new_line(10, 0, "10"));
    ast_prog_modify(new_line(15, 0, "15"));
    ast_prog_modify(new_line(40, 1, "40 X"));
    ast_prog_modify(new_line(40, 0, "40"));
    {
        line_number expect[] = { 20, 30, NO_LINE_NUMBER };
        size_t stmts[] = { 2, 1 };
        TEST(lines_are(expect, stmts));
    }

    TEST(ast_find_line(20) == ast.current->lines.array[0]);
    TEST(ast_find_line(30) == ast.current->lines.array[1]);
    TEST(ast_find_line(10) == NULL);
    TEST(ast_find_line(35) == NULL);

    ast_free_prog(ast.current);
    ast.current = NULL;
}


// Append 'line' to ast.current, which must fail, and test if exactly
// 'expect' is written. The line is freed by ast_prog_append()
static bool append_fails(ast_line* line, const char* expect)
{
    cbuf_clear(&written);
    jmp_buf here;
    jmp_buf* outer = common.on_error;
    common.on_error = &here;
    common.interactive = true;
    if (setjmp(here) == 0) {
        ast_prog_append(line);
        common.interactive = false;
        common.on_error = outer;
        return false;
    }
    common.interactive = false;
    common.on_error = outer;
    return equals_zz(cbuf_getz(&written), expect);
}


// Lines of a loaded program must have statements and come with increasing
// line numbers. The line is written with the message even when interactive,
// as it is not on the screen
static void test_append(void)
{
    ast.current = ast_new_prog(ustr_get_z("PROG"), ustr_get_z("prog.bas"));

    ast_prog_append(new_line(10, 1, "10 X"));
    ast_prog_append(new_line(20, 1, "20 X"));
    {
        line_number expect[] = { 10, 20, NO_LINE_NUMBER };
        size_t stmts[] = { 1, 1 };
        TEST(lines_are(expect, stmts));
    }

    // A line number alone, which deletes a line in the editor
    TEST(append_fails(new_line(25, 0, "25"),
        "25\n^\nprog.bas:25: error: Line 25 has no statements\n"));
    TEST(append_fails(new_line(20, 1, "20 X"),
        "20 X\n^\nprog.bas:20: error: Line 20 appears twice\n"));
    TEST(append_fails(new_line(15, 1, "15 X"),
        "15 X\n^\nprog.bas:15: error: Line 15 comes after line 20; line numbers must increase\n"));
    TEST(append_fails(new_line(NO_LINE_NUMBER, 1, "X"),
        "X\n^\nerror: Line number missing in prog.bas, after line 20\n"));
    TEST(ast.current->lines.size == 2);

    ast_free_prog(ast.current);
    ast.current = ast_new_prog(ustr_get_z("PROG"), NULL);
    TEST(append_fails(new_line(NO_LINE_NUMBER, 1, "X"),
        "X\n^\nerror: Line number missing in the program\n"));
    ast_free_prog(ast.current);
    ast.current = NULL;
}


// Tests of prog.c
void test_prog(void)
{
    cbuf_init(&written, 0);
    msg_capture(&written);

    test_modify();
    test_append();

    msg_release();
    cbuf_free(&written);
}
