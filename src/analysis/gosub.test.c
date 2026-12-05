#include <analysis/cfg.h>
#include <analysis/check.h>
#include <analysis/gosub.h>
#include <analysis/symbols.h>
#include <ast.h>
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <testing.h>
#include <stdbool.h>
#include <stdio.h>
#include "test_analysis.h"


// Messages are written here during the tests
static char_buffer written;


// Whether warn_gosubs() writes 'expect' for the program 'source'
static bool warns(const char* source, const char* expect)
{
    if (ast.current) {
        ast_free_prog(ast.current);
    }
    ast.current = ast_new_prog(ustr_get_z("PROG"), ustr_get_z("prog.bas"));
    parse_lines(source, NULL);
    resolve_lines(ast.current);
    collect_data(ast.current);
    resolve_variables(ast.current, false);
    build_cfg(ast.current);
    analysis_check_prog(ast.current);
    cbuf_clear(&written);
    warn_gosubs(ast.current);
    const char* got = cbuf_getz(&written);
    if (!equals_zz(got, expect)) {
        fprintf(stderr, "expected:\n%sgot:\n%s", expect, got);
        return false;
    }
    return true;
}


// Subroutines that return, also through others and from loops, give no
// warning
static void test_returns(void)
{
    TEST(warns("10 FOR I=1 TO 3:GOSUB 100:NEXT:GOSUB 200:END\n"
               "100 PRINT I:IF I=2 THEN RETURN\n"
               "110 GOSUB 200:RETURN\n"
               "200 ON I GOSUB 300,300:RETURN\n"
               "300 PRINT \"X\":RETURN\n",
               ""));
    // RUN empties the stack, and END leaves the program
    TEST(warns("10 GOSUB 100\n"
               "20 END\n"
               "100 IF X THEN RUN\n"
               "110 IF Y THEN END\n"
               "120 RETURN\n",
               ""));
}


// A subroutine that calls itself, directly or through another, or jumps
// back to where it was called from, gives a warning at the GOSUB
static void test_grows(void)
{
    TEST(warns("10 GOSUB 100:END\n"
               "100 IF N>0 THEN N=N-1:GOSUB 100\n"
               "110 RETURN\n",
               "100 IF N>0 THEN N=N-1:GOSUB 100\n"
               "                      ^\n"
               "prog.bas:100: warning: The subroutine in line 100 can get back to this GOSUB "
               "without RETURN, so the stack of GOSUB grows\n"));
    TEST(warns("10 GOSUB 100:END\n"
               "100 GOSUB 200:RETURN\n"
               "200 ON X GOSUB 300,100:RETURN\n"
               "300 RETURN\n",
               "100 GOSUB 200:RETURN\n"
               "    ^\n"
               "prog.bas:100: warning: The subroutine in line 200 can get back to this GOSUB "
               "without RETURN, so the stack of GOSUB grows\n"
               "200 ON X GOSUB 300,100:RETURN\n"
               "    ^\n"
               "prog.bas:200: warning: The subroutine in line 100 can get back to this GOSUB "
               "without RETURN, so the stack of GOSUB grows\n"));
    TEST(warns("10 PRINT \"MENU\"\n"
               "20 GOSUB 100\n"
               "30 GOTO 10\n"
               "100 INPUT A$:IF A$=\"\" THEN 10\n"
               "110 RETURN\n",
               "20 GOSUB 100\n"
               "   ^\n"
               "prog.bas:20: warning: The subroutine in line 100 can get back to this GOSUB "
               "without RETURN, so the stack of GOSUB grows\n"));
}


// Tests of gosub.c
void test_gosub(void)
{
    cbuf_init(&written, 0);
    msg_capture(&written);
    test_returns();
    test_grows();
    if (ast.current) {
        ast_free_prog(ast.current);
        ast.current = NULL;
    }
    msg_release();
    cbuf_free(&written);
}
