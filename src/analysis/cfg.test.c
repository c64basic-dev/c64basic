#include <analysis/cfg.h>
#include <analysis/check.h>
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


// Dumps are written here
static char_buffer dumped;


// Run all analysis of ast.current, without warnings of its own, build its
// control flow graph and check it
static void analyze(void)
{
    resolve_lines(ast.current);
    collect_data(ast.current);
    resolve_variables(ast.current, false);
    build_cfg(ast.current);
    analysis_check_prog(ast.current);
}


// Parse 'source' as the program ast.current, freeing any before it, and
// analyze it. What it writes is in 'written'
static void build(const char* source)
{
    if (ast.current) {
        ast_free_prog(ast.current);
    }
    ast.current = ast_new_prog(ustr_get_z("PROG"), ustr_get_z("prog.bas"));
    cbuf_clear(&written);
    parse_lines(source, NULL);
    analyze();
}


// Whether 'expect' is what was written
static bool wrote(const char* expect)
{
    const char* got = cbuf_getz(&written);
    if (!equals_zz(got, expect)) {
        fprintf(stderr, "expected: %s\ngot:      %s\n", expect, got);
        return false;
    }
    return true;
}


// Whether the control flow graph of ast.current is dumped as 'expect'
static bool cfg_is(const char* expect)
{
    cbuf_clear(&dumped);
    dump_cfg(&dumped, ast.current);
    const char* got = cbuf_getz(&dumped);
    if (!equals_zz(got, expect)) {
        fprintf(stderr, "expected:\n%sgot:\n%s", expect, got);
        return false;
    }
    return true;
}


// The block of statement 'n' of line 'line' of ast.current, counted from 0
static const ast_basic_block* block_of(size_t line, size_t n)
{
    const ast_stmt* stmt = ast.current->lines.items[line]->stmts.first;
    for (size_t i = 0; i < n; ++i) {
        stmt = stmt->next;
    }
    return stmt->analysis.block;
}


// The first milestone: a jump out of the inner FOR loop to NEXT of the
// outer. Lines 20 and 30 are one block, and the body of IF is a block of its
// own. Where NEXT goes on is not known yet
static void test_milestone(void)
{
    build("10 FOR I=3 TO 50\n"
          "20 UP = I / 2\n"
          "30 FOR J=2 TO UP\n"
          "40 IF I/J=INT(I/J) THEN 70\n"
          "50 NEXT J\n"
          "60 PRINT I;\n"
          "70 NEXT I\n"
          "80 PRINT\n");
    TEST(wrote(""));
    TEST(cfg_is("B0  start\n"
                "    10  FOR I=3 TO 50\n"
                "        fall -> B1\n"
                "B1  from B0; return point of FOR in line 10\n"
                "    20  UP = I / 2\n"
                "    30  FOR J=2 TO UP\n"
                "        fall -> B2\n"
                "B2  from B1; return point of FOR in line 30\n"
                "    40  IF I/J=INT(I/J) THEN\n"
                "        true -> B3   false -> B4\n"
                "B3  from B2\n"
                "    40  GOTO 70\n"
                "        goto -> B6\n"
                "B4  from B2\n"
                "    50  NEXT J\n"
                "        loop -> ?   done -> B5\n"
                "B5  from B4\n"
                "    60  PRINT I;\n"
                "        fall -> B6\n"
                "B6  from B3, B5\n"
                "    70  NEXT I\n"
                "        loop -> ?   done -> B7\n"
                "B7  from B6\n"
                "    80  PRINT\n"
                "        exit\n"));

    const ast_cfg* cfg = &ast.current->analysis.cfg;
    TEST(cfg->built && cfg->count == 8);
    TEST(block_of(1, 0) == cfg->blocks[1] && block_of(2, 0) == cfg->blocks[1]);
    TEST(cfg->blocks[1]->count == 2);
    TEST(cfg->blocks[1]->return_point_of == ast.current->lines.items[0]->stmts.first);
    TEST(cfg->blocks[6]->predecessors == 2 && cfg->blocks[0]->predecessors == 0);
    const ast_edge* edge = &cfg->blocks[4]->edges[0];
    TEST(edge->kind == edge_loop && !edge->target);
}


// GOSUB and ON ... GOSUB are return points; ON goes on when its number is not
// among the line numbers; a line that does not exist is an error; RUN starts
// again; statements after GOTO are unreachable; RETURN goes back to where it
// is not known
static void test_jumps(void)
{
    build("10 PRINT \"START\":GOSUB 100:GOSUB 100\n"
          "20 ON X GOTO 30,40,999\n"
          "25 ON X GOSUB 100,100\n"
          "30 IF A THEN PRINT \"A\":IF B THEN 50\n"
          "40 X=X+1:IF X<3 GOTO 20\n"
          "50 FOR I=1 TO 2:PRINT I:NEXT I,J\n"
          "60 GOTO 70:PRINT \"NEVER\"\n"
          "70 REM COMMENT\n"
          "80 RUN 10\n"
          "90 END\n"
          "100 PRINT \"SUB\":RETURN\n");
    TEST(wrote("20 ON X GOTO 30,40,999\n"
               "                   ^\n"
               "prog.bas:20: warning: Line 999 does not exist\n"));
    TEST(cfg_is("B0  start; from B13\n"
                "    10   PRINT \"START\"\n"
                "         GOSUB 100\n"
                "         call -> B15   resume -> B1\n"
                "B1  from B0; return point of GOSUB in line 10\n"
                "    10   GOSUB 100\n"
                "         call -> B15   resume -> B2\n"
                "B2  from B1, B8; return point of GOSUB in line 10\n"
                "    20   ON X GOTO 30,40,999\n"
                "         goto -> B4   goto -> B7   error   fall -> B3\n"
                "B3  from B2\n"
                "    25   ON X GOSUB 100,100\n"
                "         call -> B15   call -> B15   resume -> B4\n"
                "B4  from B2, B3; return point of ON ... GOSUB in line 25\n"
                "    30   IF A THEN\n"
                "         true -> B5   false -> B7\n"
                "B5  from B4\n"
                "    30   PRINT \"A\"\n"
                "         IF B THEN\n"
                "         true -> B6   false -> B7\n"
                "B6  from B5\n"
                "    30   GOTO 50\n"
                "         goto -> B9\n"
                "B7  from B2, B4, B5\n"
                "    40   X=X+1\n"
                "         IF X<3 GOTO\n"
                "         true -> B8   false -> B9\n"
                "B8  from B7\n"
                "    40   GOTO 20\n"
                "         goto -> B2\n"
                "B9  from B6, B7\n"
                "    50   FOR I=1 TO 2\n"
                "         fall -> B10\n"
                "B10  from B9; return point of FOR in line 50\n"
                "    50   PRINT I\n"
                "         NEXT I,J\n"
                "         loop -> ?   done -> B11\n"
                "B11  from B10\n"
                "    60   GOTO 70\n"
                "         goto -> B13\n"
                "B12  unreachable\n"
                "    60   PRINT \"NEVER\"\n"
                "         fall -> B13\n"
                "B13  from B11, B12\n"
                "    70   REM COMMENT\n"
                "    80   RUN 10\n"
                "         run -> B0\n"
                "B14  unreachable\n"
                "    90   END\n"
                "         exit\n"
                "B15  from B0, B1, B3\n"
                "    100  PRINT \"SUB\"\n"
                "         RETURN\n"
                "         return -> ?\n"));
    TEST(ast.current->analysis.cfg.blocks[15]->predecessors == 4);
}


// What happens at the end of the program: the edges that would go on to the
// next statement end the program instead, and so does what stops it, but
// CONT, which goes on with itself
static void test_end_of_program(void)
{
    build("10 FOR I=1 TO 2\n");
    TEST(cfg_is("B0  start\n"
                "    10  FOR I=1 TO 2\n"
                "        exit\n"));

    build("10 GOSUB 10\n");
    TEST(cfg_is("B0  start; from B0\n"
                "    10  GOSUB 10\n"
                "        call -> B0   exit\n"));

    build("10 IF A THEN\n");
    TEST(cfg_is("B0  start\n"
                "    10  IF A THEN\n"
                "        exit   exit\n"));

    build("10 NEXT:RUN\n");
    TEST(cfg_is("B0  start; from B1\n"
                "    10  NEXT\n"
                "        loop -> ?   done -> B1\n"
                "B1  from B0\n"
                "    10  RUN\n"
                "        run -> B0\n"));

    build("10 STOP:NEW:LIST:CONT:LOAD \"X\"\n");
    TEST(cfg_is("B0  start\n"
                "    10  STOP\n"
                "        exit\n"
                "B1  unreachable\n"
                "    10  NEW\n"
                "        exit\n"
                "B2  unreachable\n"
                "    10  LIST\n"
                "        exit\n"
                "B3  from B3\n"
                "    10  CONT\n"
                "        cont -> B3\n"
                "B4  unreachable\n"
                "    10  LOAD \"X\"\n"
                "        exit\n"));
}


// A program without lines has no blocks
static void test_empty(void)
{
    build("");
    TEST(cfg_is(""));
    TEST(ast.current->analysis.cfg.built && ast.current->analysis.cfg.count == 0);
}


// The graph can be built again, also after the program has changed
static void test_rebuild(void)
{
    const char* before =
        "B0  start\n"
        "    10  A=1\n"
        "    20  PRINT A\n"
        "        exit\n";
    build("10 A=1\n20 PRINT A\n");
    TEST(cfg_is(before));
    build_cfg(ast.current);
    analysis_check_prog(ast.current);
    TEST(cfg_is(before));

    ast_prog_modify(parse_line("30 GOTO 20", NULL));
    analyze();
    TEST(cfg_is("B0  start\n"
                "    10  A=1\n"
                "        fall -> B1\n"
                "B1  from B0, B1\n"
                "    20  PRINT A\n"
                "    30  GOTO 20\n"
                "        goto -> B1\n"));
    TEST(block_of(1, 0)->index == 1 && block_of(2, 0)->index == 1);
}


// The names of edge kinds
static void test_edge_names(void)
{
    TEST(equals_zz(edge_name(edge_undefined), "(undefined)"));
    TEST(equals_zz(edge_name(edge_fall), "fall"));
    TEST(equals_zz(edge_name(edge_cont), "cont"));
    TEST(equals_zz(edge_name(edge_error), "error"));
    TEST(equals_zz(edge_name(edge_end_of_values), "(bad)"));
}


// Tests of cfg.c
void test_cfg(void)
{
    cbuf_init(&written, 0);
    cbuf_init(&dumped, 0);
    msg_capture(&written);
    test_milestone();
    test_jumps();
    test_end_of_program();
    test_empty();
    test_rebuild();
    test_edge_names();
    ast_free_prog(ast.current);
    ast.current = NULL;
    msg_release();
    cbuf_free(&dumped);
    cbuf_free(&written);
}
