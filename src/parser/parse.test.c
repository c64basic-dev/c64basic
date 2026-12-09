#include <ast.h>
#include <common.h>
#include <parser/init.h>
#include <parser/parse.h>
#include <runtime.h>
#include <testing.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "test_parser.h"


// Directory for files written by the tests; given by the build
#ifndef TEST_DIR
    #define TEST_DIR "out/test/"
#endif


// Messages are written here while the tests run
static char_buffer written;


// Line kept by parsed_expr() until the next call or the end of the tests
static ast_line* kept_line;


// Report a mismatch between 'expected' and 'got' for 'line'
static bool report(const char* line, const char* expected, const char* got)
{
    bool ok = equals_zz(got, expected);
    if (!ok) {
        fprintf(stderr, "line:     \"%s\"\n", line);
        fprintf(stderr, "expected: %s\n", expected);
        fprintf(stderr, "got:      %s\n", got);
    }
    return ok;
}


// Parse 'line' and compare its compact form, see ast_dump_line(), with
// 'expected', and what is written, such as warnings, with 'expected_written'.
// Not being interactive, a message includes the source line
static bool parse_writes(const char* line, const char* expected, const char* expected_written)
{
    cbuf_clear(&written);
    ast_line* parsed = parse_line(line, NULL);
    ast_check_line(parsed);
    char_buffer got;
    cbuf_init(&got, 0);
    ast_dump_line(&got, parsed);
    bool ok = report(line, expected, cbuf_getz(&got));
    cbuf_free(&got);
    ast_free_line(parsed);
    return report(line, expected_written, cbuf_getz(&written)) && ok;
}


// Parse 'line', which must give no messages, and compare its compact form
// with 'expected'
static bool parse_matches(const char* line, const char* expected)
{
    return parse_writes(line, expected, "");
}


// Parse 'line', which must fail, and compare what is written with 'expected'.
// As in the editor, the source line itself is not written, only the '^' under
// it. As the one who catches the error, it calls parser_recover()
static bool parse_fails(const char* line, const char* expected)
{
    cbuf_clear(&written);
    jmp_buf here;
    jmp_buf* outer = common.on_error;
    common.on_error = &here;
    common.interactive = true;
    if (setjmp(here) == 0) {
        ast_free_line(parse_line(line, NULL));
        common.interactive = false;
        common.on_error = outer;
        fprintf(stderr, "line:     \"%s\"\n", line);
        fprintf(stderr, "expected: an error\n");
        return false;
    }
    common.interactive = false;
    common.on_error = outer;
    parser_recover();
    return report(line, expected, cbuf_getz(&written));
}


// Check that 'line' parses to 'expected'; a failure reports the caller's line
#define parse_check(line, expected) TEST(parse_matches(line, expected))


// Check that 'line' fails with the message 'expected'
#define parse_error_check(line, expected) TEST(parse_fails(line, expected))


// Check that 'line' parses to 'expected' and writes 'expected_written'
#define parse_warning_check(line, expected, expected_written) \
    TEST(parse_writes(line, expected, expected_written))


// Parse 'line', which must give no messages, and compare the text LIST shows
// of it, see ast_line.listing, with 'expected'
static bool lists_as(const char* line, const char* expected)
{
    cbuf_clear(&written);
    ast_line* parsed = parse_line(line, NULL);
    bool ok = report(line, expected, parsed->listing);
    ast_free_line(parsed);
    return report(line, "", cbuf_getz(&written)) && ok;
}


// Check that LIST shows 'line' as 'expected'
#define list_check(line, expected) TEST(lists_as(line, expected))


// The expression 'source', parsed as the argument of FRE(), which takes
// either type. It lives until the next call
static const ast_expr* parsed_expr(const char* source)
{
    char_buffer line;
    cbuf_init(&line, 0);
    cbuf_putz(&line, "A=FRE(");
    cbuf_putz(&line, source);
    cbuf_putc(&line, ')');
    ast_free_line(kept_line);
    kept_line = parse_line(cbuf_getz(&line), NULL);
    cbuf_free(&line);
    const ast_stmt* stmt = kept_line->stmts.first;
    return stmt->param.items[1]->arguments.items[0];
}


// Result type of the expression 'source'
static result_type result_of(const char* source)
{
    return parsed_expr(source)->result;
}


// Line numbers, empty statements and REM. A line with something after the
// line number but no statements gets nop; a line number alone does not, as
// it deletes the line in the editor
static void test_lines(void)
{
    parse_check("", "");
    parse_check("   ", "");
    parse_check("10", "10");
    parse_check("10   ", "10");
    parse_check("1 0", "10");
    parse_check("10 END", "10 END");
    parse_check("10END", "10 END");
    parse_check("::END::END:", "END: END");
    parse_check("10 REM END", "10 nop");
    parse_check("10REM", "10 nop");
    parse_check("10 :", "10 nop");
    parse_check("10 ::", "10 nop");
    parse_check("REM", "nop");
    parse_check(":", "nop");
    parse_check("END:REM:END", "END");
    parse_check("END\nSTOP", "END");
}


// Statements without parameters, and RUN and LIST with line numbers. CONT
// in a program never ends, which is warned of, but not in direct mode
static void test_simple_stmts(void)
{
    parse_check("CLR", "CLR");
    parse_check("CONT", "CONT");
    parse_warning_check("10 PRINT:CONT", "10 PRINT: CONT",
        "10 PRINT:CONT\n         ^\nLINE 10: warning: CONT in a program goes on with CONT "
        "itself, so the program never ends, as on the C64\n");
    parse_check("END", "END");
    parse_check("NEW", "NEW");
    parse_check("RESTORE", "RESTORE");
    parse_check("RETURN", "RETURN");
    parse_check("STOP", "STOP");

    parse_check("RUN", "RUN");
    parse_check("RUN 100", "RUN(#100)");
    parse_check("RUN1 0", "RUN(#10)");

    parse_check("LIST", "LIST(#0, #max)");
    parse_check("LIST 10", "LIST(#10, #10)");
    parse_check("LIST 10-", "LIST(#10, #max)");
    parse_check("LIST -20", "LIST(#0, #20)");
    parse_check("LIST 10-20", "LIST(#10, #20)");
    parse_check("LIST-", "LIST(#0, #max)");

    parse_error_check("END 1", "    ^\nerror: ':' or end of line expected\n");
    parse_error_check("RUN A", "    ^\nerror: ':' or end of line expected\n");
}


// LET and assignment without LET
static void test_assignment(void)
{
    parse_check("LET A=1", "LET(A, 1)");
    parse_check("A=1", "LET(A, 1)");
    parse_check("A%=2", "LET(A%, 2)");
    parse_check("A$=\"X\"", "LET(A$, \"X\")");
    parse_check("AB(1,2)=3", "LET(AB(1, 2), 3)");
    parse_check("A%(I)=J%", "LET(A%(I), J%)");
    parse_check("A$(0)=B$", "LET(A$(0), B$)");
    parse_check("ABC=1", "LET(ABC, 1)");
    parse_check("A B C=1", "LET(ABC, 1)");
    parse_check("A=B=C", "LET(A, eq(B, C))");
    parse_check("A=1:B=2", "LET(A, 1): LET(B, 2)");

    parse_error_check("A", " ^\nerror: Syntax error\n");
    parse_error_check("A=", "  ^\nerror: Syntax error\n");
    parse_error_check("A==1", "  ^\nerror: Syntax error\n");
    parse_error_check("LET", "   ^\nerror: Syntax error\n");
    parse_error_check("LET 1=2", "    ^\nerror: Syntax error\n");
    parse_error_check("A$=1", "   ^\nerror: Type mismatch: string expected\n");
    parse_error_check("A=\"X\"", "  ^\nerror: Type mismatch: number expected\n");
    parse_error_check("A%=\"X\"", "   ^\nerror: Type mismatch: number expected\n");
    parse_error_check("A(\"X\")=1", "  ^\nerror: Type mismatch: number expected\n");
    parse_error_check("10 A", "    ^\nLINE 10: error: Syntax error\n");
}


// DIM, READ, GET and GET#
static void test_variable_lists(void)
{
    parse_check("DIM A(10)", "DIM(A(10))");
    parse_check("DIM A(10),B$(2,3),C%(N)", "DIM(A(10), B$(2, 3), C%(N))");
    parse_check("DIM C", "DIM(C)");
    parse_check("READ A,B$,C(1)", "READ(A, B$, C(1))");
    parse_check("GET A$", "GET(A$)");
    parse_check("GET A$,B", "GET(A$, B)");
    parse_check("GET#1,A$", "GET#(1, A$)");
    parse_check("GET # F+1, A$, B%", "GET#(add(F, 1), A$, B%)");

    parse_error_check("DIM", "   ^\nerror: Syntax error\n");
    parse_error_check("DIM A(\"X\")", "      ^\nerror: Type mismatch: number expected\n");
    parse_error_check("READ A,", "       ^\nerror: Syntax error\n");
    parse_error_check("GET 1", "    ^\nerror: Syntax error\n");
    parse_error_check("GET#1", "     ^\nerror: Syntax error\n");
    parse_error_check("GET#\"X\",A", "    ^\nerror: Type mismatch: number expected\n");
}


// INPUT and INPUT#. As on the C64, the prompt of INPUT can only be a string
// literal followed by ';', and "INPUT #" with a space is an error
static void test_input(void)
{
    parse_check("INPUT A", "INPUT(A)");
    parse_check("INPUT A,B$,C%(1)", "INPUT(A, B$, C%(1))");
    parse_check("INPUT \"NAME\";N$", "INPUT(\"NAME\", N$)");
    parse_check("INPUT \"X,Y\";X,Y", "INPUT(\"X,Y\", X, Y)");
    parse_check("INPUT \"\";A", "INPUT(\"\", A)");
    parse_check("INPUT#1,A$", "INPUT#(1, A$)");
    parse_check("INPUT# F+1, A, B$", "INPUT#(add(F, 1), A, B$)");
    parse_check("INPUT A:END", "INPUT(A): END");

    ast_line* line = parse_line("INPUT \"N\";A$", NULL);
    const ast_stmt* stmt = line->stmts.first;
    TEST(stmt->param.count == 2);
    TEST(stmt->param.items[0]->tag == e_string);
    TEST(stmt->param.items[0]->source_pos == 6);
    TEST(stmt->param.items[1]->tag == e_varref);
    ast_free_line(line);

    parse_error_check("INPUT", "     ^\nerror: Syntax error\n");
    parse_error_check("INPUT \"X\",A", "         ^\nerror: ';' expected after the prompt of INPUT\n");
    parse_error_check("INPUT \"X\"A", "         ^\nerror: ';' expected after the prompt of INPUT\n");
    parse_error_check("INPUT \"X\";", "          ^\nerror: Syntax error\n");
    parse_error_check("INPUT A$;\"X\"", "        ^\nerror: ':' or end of line expected\n");
    parse_error_check("INPUT 1", "      ^\nerror: Syntax error\n");
    parse_error_check("INPUT #1,A", "      ^\nerror: Syntax error\n");
    parse_error_check("INPUT#1", "       ^\nerror: Syntax error\n");
    parse_error_check("INPUT#\"X\",A", "      ^\nerror: Type mismatch: number expected\n");
    parse_error_check("INPUT A,", "        ^\nerror: Syntax error\n");
}


// PRINT, PRINT# and CMD. Separators and TAB( and SPC( are kept in the order
// written; expressions may follow each other without a separator
static void test_print(void)
{
    parse_check("PRINT", "PRINT");
    parse_check("?", "PRINT");
    parse_check("PRINT 1", "PRINT(1)");
    parse_check("PRINT 1,2;3", "PRINT(1, comma, 2, semicolon, 3)");
    parse_check("PRINT 1,2;", "PRINT(1, comma, 2, semicolon)");
    parse_check("PRINT ;;,", "PRINT(semicolon, semicolon, comma)");
    parse_check("PRINT \"A\"B\"C\"", "PRINT(\"A\", B, \"C\")");
    parse_check("PRINT \"A\"(1)", "PRINT(\"A\", 1)");
    parse_check("PRINT A(1)", "PRINT(A(1))");
    parse_check("PRINT 1 2", "PRINT(12)");
    parse_check("PRINT A-1", "PRINT(sub(A, 1))");
    parse_check("PRINT -1;+2;NOT 3", "PRINT(unary_minus(1), semicolon, unary_plus(2), semicolon, NOT(3))");
    parse_check("PRINT A=B", "PRINT(eq(A, B))");
    parse_check("PRINT SIN(1)FN F(2)\xCF\x80", "PRINT(SIN(1), FN F(2), 3.14159265)");
    parse_check("PRINT TAB(5)\"X\"SPC(2);\"Y\"", "PRINT(TAB(5), \"X\", SPC(2), semicolon, \"Y\")");
    parse_check("PRINT TAB (3)\"X\"", "PRINT(TAB(3), \"X\")");
    parse_check("PRINT:END", "PRINT: END");
    parse_check("PRINT 1;:END", "PRINT(1, semicolon): END");
    parse_check("IF A THEN PRINT \"X\"", "IF(A) {PRINT(\"X\")}");

    parse_check("PRINT#1", "PRINT#(1)");
    parse_check("PRINT#1,A;B", "PRINT#(1, A, semicolon, B)");
    parse_check("PRINT#1,", "PRINT#(1)");
    parse_check("PRINT#1,,A", "PRINT#(1, comma, A)");
    parse_check("PRINT# F+1, \"X\";", "PRINT#(add(F, 1), \"X\", semicolon)");
    parse_check("CMD 4", "CMD(4)");
    parse_check("CMD 4,\"X\";TAB(2)", "CMD(4, \"X\", semicolon, TAB(2))");

    // The array TA for "TAB (3)", as on the C64, and nodes without a value
    ast_line* line = parse_line("PRINT TAB (3);TAB(4)", NULL);
    const ast_expr_array* param = &line->stmts.first->param;
    TEST(param->count == 3);
    TEST(param->items[0]->tag == e_varref);
    TEST(param->items[0]->src.varref.type == v_float_array);
    TEST(param->items[1]->tag == e_semicolon && param->items[1]->result == r_undefined);
    TEST(param->items[2]->tag == e_TAB && param->items[2]->result == r_undefined);
    TEST(param->items[2]->source_pos == 14);
    ast_free_line(line);

    parse_error_check("PRINT )", "      ^\nerror: Syntax error\n");
    parse_error_check("PRINT 1)", "       ^\nerror: Syntax error\n");
    parse_error_check("PRINT #1", "      ^\nerror: Syntax error\n");
    parse_error_check("PRINT TAB(\"X\")", "          ^\nerror: Type mismatch: number expected\n");
    parse_error_check("PRINT TAB(1", "           ^\nerror: Syntax error\n");
    parse_error_check("PRINT SPC()", "          ^\nerror: Syntax error\n");
    parse_error_check("PRINT A=TAB(1)", "        ^\nerror: Syntax error\n");
    parse_error_check("A=TAB(1)", "  ^\nerror: Syntax error\n");
    parse_error_check("PRINT \"A\"-1", "      ^\nerror: Type mismatch: number expected\n");
    parse_error_check("PRINT#", "      ^\nerror: Syntax error\n");
    parse_error_check("PRINT#\"X\"", "      ^\nerror: Type mismatch: number expected\n");
    parse_error_check("PRINT#1 A", "        ^\nerror: ':' or end of line expected\n");
    parse_error_check("CMD", "   ^\nerror: Syntax error\n");
}


// FOR and NEXT
static void test_for_next(void)
{
    parse_check("FOR I=1 TO 10", "FOR(I, 1, 10)");
    parse_check("FOR I=1 TO 10 STEP 2", "FOR(I, 1, 10, 2)");
    parse_check("FORI=ATOBSTEP-1", "FOR(I, A, B, unary_minus(1))");
    parse_check("NEXT", "NEXT");
    parse_check("NEXT I", "NEXT(I)");
    parse_check("NEXT J,I", "NEXT(J, I)");
    parse_check("FOR I=1 TO 2:NEXT", "FOR(I, 1, 2): NEXT");

    // An integer is allowed too, unlike on the C64; a STEP that is not
    // whole gives a warning then
    parse_check("FOR I%=1 TO 2:NEXT I%", "FOR(I%, 1, 2): NEXT(I%)");
    parse_check("FOR I=1 TO 2 STEP .5", "FOR(I, 1, 2, .5)");
    parse_warning_check("FOR I%=1 TO 2 STEP -.5", "FOR(I%, 1, 2, unary_minus(.5))",
        "FOR I%=1 TO 2 STEP -.5\n                   ^\nwarning: STEP is not a whole number, "
        "but the variable is an integer, so it is rounded down after each step\n");
    parse_error_check("FOR I$=1 TO 2",
        "    ^\nerror: The variable of FOR must be a simple numeric variable\n");
    parse_error_check("FOR I(1)=1 TO 2",
        "    ^\nerror: The variable of FOR must be a simple numeric variable\n");
    parse_error_check("FOR I=1", "       ^\nerror: TO expected\n");
    parse_error_check("FOR I=\"X\" TO 2", "      ^\nerror: Type mismatch: number expected\n");
    parse_error_check("FOR I=1 TO 2 STEP \"X\"",
        "                  ^\nerror: Type mismatch: number expected\n");
    parse_error_check("NEXT I$",
        "     ^\nerror: The variable of NEXT must be a simple numeric variable\n");
    parse_error_check("NEXT I,", "       ^\nerror: Syntax error\n");
}


// DEF FN and calls of functions defined by it
static void test_def_fn(void)
{
    parse_check("DEF FN F(X)=X*2", "DEF(FN F(X), mul(X, 2))");
    parse_check("DEFFNAB(X)=SIN(X)", "DEF(FN AB(X), SIN(X))");
    parse_check("A=FN F(X)", "LET(A, FN F(X))");
    parse_check("A=FN AB(1)+1", "LET(A, add(FN AB(1), 1))");
    parse_check("A=FN F(FN G(2))", "LET(A, FN F(FN G(2)))");

    parse_error_check("DEF F(X)=1", "    ^\nerror: FN expected after DEF\n");
    parse_error_check("DEF FN F$(X)=1",
        "        ^\nerror: A function name cannot end in '$' or '%'\n");
    parse_error_check("DEF FN F%(X)=1",
        "        ^\nerror: A function name cannot end in '$' or '%'\n");
    parse_error_check("DEF FN F(X$)=1",
        "         ^\nerror: The parameter of a function must be a simple floating point variable\n");
    parse_error_check("DEF FN F(X)=\"A\"", "            ^\nerror: Type mismatch: number expected\n");
    parse_error_check("DEF FN F(X,Y)=1", "          ^\nerror: Syntax error\n");
    parse_error_check("DEF FN 1(X)=1", "       ^\nerror: Function name expected after FN\n");
    parse_error_check("A=FN F", "      ^\nerror: Syntax error\n");
    parse_error_check("A=FN F(\"X\")", "       ^\nerror: Type mismatch: number expected\n");
    parse_error_check("A$=FN F(1)", "   ^\nerror: Type mismatch: string expected\n");
}


// Statements with a list of typed parameters
static void test_typed_stmts(void)
{
    parse_check("POKE 53280,0", "POKE(53280, 0)");
    parse_check("WAIT 198,1", "WAIT(198, 1)");
    parse_check("WAIT 1,2,3", "WAIT(1, 2, 3)");
    parse_check("SYS 64738", "SYS(64738)");
    parse_check("CLOSE 1", "CLOSE(1)");
    parse_check("OPEN 1", "OPEN(1)");
    parse_check("OPEN 1,8,15,\"I\"", "OPEN(1, 8, 15, \"I\")");
    parse_check("LOAD", "LOAD");
    parse_check("LOAD \"X\",8,1", "LOAD(\"X\", 8, 1)");
    parse_check("SAVE \"X\",8", "SAVE(\"X\", 8)");
    parse_check("VERIFY N$", "VERIFY(N$)");
    parse_check("SYSTEM \"ls\"", "SYSTEM(\"ls\")");
    parse_check("SYSTEM C$+\"X\":PRINT ST", "SYSTEM(concat(C$, \"X\")): PRINT(ST)");
    parse_error_check("SYSTEM 1", "       ^\nerror: Type mismatch: string expected\n");
    parse_error_check("SYSTEM", "      ^\nerror: Syntax error\n");

    parse_error_check("POKE 1", "      ^\nerror: Syntax error\n");
    parse_error_check("POKE 1,2,3", "        ^\nerror: ':' or end of line expected\n");
    parse_error_check("POKE 1,\"X\"", "       ^\nerror: Type mismatch: number expected\n");
    parse_error_check("WAIT 1", "      ^\nerror: Syntax error\n");
    parse_check("SYS 49152:END", "SYS(49152): END");
    parse_check("SYS A+1", "SYS(add(A, 1))");
    parse_warning_check("SYS 49152,1,2:END", "SYS(49152): END",
        "SYS 49152,1,2:END\n         ^\nwarning: Parameters for machine code after the address of SYS are not supported; ignored\n");
    parse_warning_check("SYS 49152,\"A:B\",8", "SYS(49152)",
        "SYS 49152,\"A:B\",8\n         ^\nwarning: Parameters for machine code after the address of SYS are not supported; ignored\n");
    parse_error_check("SYS", "   ^\nerror: Syntax error\n");
    parse_error_check("SYS \"X\"", "    ^\nerror: Type mismatch: number expected\n");
    parse_error_check("CLOSE", "     ^\nerror: Syntax error\n");
    parse_error_check("LOAD 8", "     ^\nerror: Type mismatch: string expected\n");
    parse_error_check("OPEN 1,8,15,16", "            ^\nerror: Type mismatch: string expected\n");
}


// GOTO, GOSUB, GO TO and ON. The C64 quirks are accepted with a warning: a
// missing line number is line 0, and the rest of the statement after the
// line number of GOTO and GOSUB is ignored
static void test_jumps(void)
{
    parse_check("GOTO 100", "GOTO(#100)");
    parse_check("GOTO1 0", "GOTO(#10)");
    parse_check("GOSUB 200", "GOSUB(#200)");
    parse_check("GO TO 20", "GOTO(#20)");
    parse_check("GOTO 10:END", "GOTO(#10): END");
    parse_check("10 GOSUB 20:GOTO 10", "10 GOSUB(#20): GOTO(#10)");

    parse_warning_check("GOTO", "GOTO(#0)",
        "GOTO\n    ^\nwarning: No line number, so it goes to line 0, as on the C64\n");
    parse_warning_check("GOSUB:END", "GOSUB(#0): END",
        "GOSUB:END\n     ^\nwarning: No line number, so it goes to line 0, as on the C64\n");
    parse_warning_check("GOTO 30 XYZ:END", "GOTO(#30): END",
        "GOTO 30 XYZ:END\n        ^\nwarning: The rest of the statement is ignored, as on the C64\n");
    parse_warning_check("GOSUB 60 \"A:B\":END", "GOSUB(#60): END",
        "GOSUB 60 \"A:B\":END\n         ^\nwarning: The rest of the statement is ignored, as on the C64\n");
    parse_warning_check("GOTO 100+A", "GOTO(#100)",
        "GOTO 100+A\n        ^\nwarning: The rest of the statement is ignored, as on the C64\n");
    parse_warning_check("GOTO A", "GOTO(#0)",
        "GOTO A\n     ^\nwarning: No line number, so it goes to line 0, as on the C64\n"
        "GOTO A\n     ^\nwarning: The rest of the statement is ignored, as on the C64\n");
    parse_warning_check("10 GOTO", "10 GOTO(#0)",
        "10 GOTO\n       ^\nLINE 10: warning: No line number, so it goes to line 0, as on the C64\n");

    parse_check("ON X GOTO 10", "ON_GOTO(X, #10)");
    parse_check("ON X GOTO 10,20,30", "ON_GOTO(X, #10, #20, #30)");
    parse_check("ON I+1 GOSUB 100, 200", "ON_GOSUB(add(I, 1), #100, #200)");
    parse_check("ONXGOTO10,20:END", "ON_GOTO(X, #10, #20): END");
    parse_warning_check("ON 2 GOTO 40,,50", "ON_GOTO(2, #40, #0, #50)",
        "ON 2 GOTO 40,,50\n             ^\nwarning: No line number, so it goes to line 0, as on the C64\n");
    parse_warning_check("ON X GOSUB", "ON_GOSUB(X, #0)",
        "ON X GOSUB\n          ^\nwarning: No line number, so it goes to line 0, as on the C64\n");

    parse_error_check("GO SUB 10", "   ^\nerror: TO expected after GO\n");
    parse_error_check("GO", "  ^\nerror: TO expected after GO\n");
    parse_error_check("ON X GO TO 90", "     ^\nerror: GOTO or GOSUB expected\n");
    parse_error_check("ON X", "    ^\nerror: GOTO or GOSUB expected\n");
    parse_error_check("ON \"A\" GOTO 1", "   ^\nerror: Type mismatch: number expected\n");
    parse_error_check("ON X GOTO 10 Y", "             ^\nerror: ':' or end of line expected\n");
}


// IF in its three forms. The body is the rest of the line, and a line number
// after THEN or GOTO becomes GOTO first in the body
static void test_if(void)
{
    parse_check("IF A THEN 100", "IF(A) {GOTO(#100)}");
    parse_check("IF A GOTO 100", "IF(A) {GOTO(#100)}");
    parse_check("IF A THEN GOTO 100", "IF(A) {GOTO(#100)}");
    parse_check("IFA=5THEN100", "IF(eq(A, 5)) {GOTO(#100)}");
    parse_check("IF A THEN 1 00", "IF(A) {GOTO(#100)}");
    parse_check("IF A THEN END", "IF(A) {END}");
    parse_check("IF A THEN END:STOP", "IF(A) {END: STOP}");
    parse_check("IF A THEN 100:END", "IF(A) {GOTO(#100): END}");
    parse_check("IF A GOTO 100:END", "IF(A) {GOTO(#100): END}");
    parse_check("IF A THEN B=1:C=2", "IF(A) {LET(B, 1): LET(C, 2)}");
    parse_check("IF A THEN IF B THEN END:STOP", "IF(A) {IF(B) {END: STOP}}");
    parse_check("END:IF A THEN STOP", "END: IF(A) {STOP}");
    parse_check("10 IF A<1 AND B$=\"X\" THEN 20", "10 IF(AND(lt(A, 1), eq(B$, \"X\"))) {GOTO(#20)}");
    parse_check("IF A$ THEN END", "IF(A$) {END}");
    parse_check("IF \"\" THEN END", "IF(\"\") {END}");
    parse_check("IF A THEN", "IF(A) {}");
    parse_check("IF A THEN REM X", "IF(A) {}");
    parse_check("IF A THEN:END", "IF(A) {END}");
    parse_check("IF A THEN::", "IF(A) {}");

    parse_warning_check("IF A THEN 100 X:END", "IF(A) {GOTO(#100): END}",
        "IF A THEN 100 X:END\n              ^\nwarning: The rest of the statement is ignored, as on the C64\n");
    parse_warning_check("IF A GOTO", "IF(A) {GOTO(#0)}",
        "IF A GOTO\n         ^\nwarning: No line number, so it goes to line 0, as on the C64\n");

    parse_error_check("IF", "  ^\nerror: Syntax error\n");
    parse_error_check("IF A", "    ^\nerror: THEN or GOTO expected\n");
    parse_error_check("IF A END", "     ^\nerror: THEN or GOTO expected\n");
    parse_error_check("IF A THEN .5", "          ^\nerror: Syntax error\n");
    parse_error_check("IF A THEN B", "           ^\nerror: Syntax error\n");
}


// DATA. The values read as numbers were checked against READ on the C64. A
// quoted item is never a number, as READ on the C64 rejects it for a number
static void test_data(void)
{
    parse_check("DATA 1,2,3", "DATA(\"1\"=1, \"2\"=2, \"3\"=3)");
    parse_check("DATA 1 2, -3 ,.,E5,-,,1E,+4",
        "DATA(\"1 2\"=12, \"-3 \"=-3, \".\"=0, \"E5\"=0, \"-\"=0, \"\"=0, \"1E\"=1, \"+4\"=4)");
    parse_check("DATA 1.5,-.5E1,1e3,2E-1", "DATA(\"1.5\"=1.5, \"-.5E1\"=-5, \"1e3\"=1000, \"2E-1\"=.2)");
    parse_check("DATA  AB  ,\"Q,R\", \"S\" ,", "DATA(\"AB  \", \"Q,R\", \"S\", \"\"=0)");
    parse_check("DATA \"5\"", "DATA(\"5\")");
    parse_check("DATA \"\"", "DATA(\"\")");
    parse_check("DATA \"AB", "DATA(\"AB\")");
    parse_check("DATA", "DATA(\"\"=0)");
    parse_check("DATA ,", "DATA(\"\"=0, \"\"=0)");
    parse_check("DATA 1X,1 X,X1,1E400", "DATA(\"1X\", \"1 X\", \"X1\", \"1E400\")");
    parse_check("DATA PRINT,REM,GOTO 10", "DATA(\"PRINT\", \"REM\", \"GOTO 10\")");
    parse_check("DATA A\"B\"C", "DATA(\"A\"B\"C\")");
    parse_check("DATA 1:END", "DATA(\"1\"=1): END");
    parse_check("DATA 1,\"A:B\":END", "DATA(\"1\"=1, \"A:B\"): END");
    parse_check("10 DATA 1:DATA 2", "10 DATA(\"1\"=1): DATA(\"2\"=2)");

    // READ on the C64 finds DATA only at the start of a line or after ':',
    // whether or not it is in the body of IF, so DATA right after THEN is
    // never read
    parse_check("IF A THEN :DATA 1", "IF(A) {DATA(\"1\"=1)}");
    parse_check("IF A THEN END:DATA 1", "IF(A) {END: DATA(\"1\"=1)}");
    parse_check("IF A GOTO 10:DATA 1", "IF(A) {GOTO(#10): DATA(\"1\"=1)}");
    parse_check("IF A THEN 10:DATA 1", "IF(A) {GOTO(#10): DATA(\"1\"=1)}");
    parse_warning_check("IF A THEN DATA 1", "IF(A) {nop}",
        "IF A THEN DATA 1\n          ^\nwarning: DATA right after THEN is never read, as on the C64\n");
    parse_warning_check("IF A THEN DATA 1:DATA 2", "IF(A) {nop: DATA(\"2\"=2)}",
        "IF A THEN DATA 1:DATA 2\n          ^\nwarning: DATA right after THEN is never read, as on the C64\n");
    parse_warning_check("IF A THEN IF B THEN DATA 1", "IF(A) {IF(B) {nop}}",
        "IF A THEN IF B THEN DATA 1\n                    ^\nwarning: DATA right after THEN is never read, as on the C64\n");
    parse_check("IF A THEN IF B THEN :DATA 1", "IF(A) {IF(B) {DATA(\"1\"=1)}}");

    ast_line* line = parse_line("DATA \xC3\x86\xC3\x98 ,\"\xC3\xA5\"", NULL);
    const ast_data_list* data = &line->stmts.first->src.data;
    TEST(data->count == 2);
    TEST(data->items[0].codes == 3 && data->items[0].text.len == 5);
    TEST(data->items[1].codes == 1 && data->items[1].text.len == 2);
    TEST(!data->items[0].is_number && !data->items[1].is_number);
    ast_free_line(line);

    // The value of a number tells if it is an integer, as for a literal
    line = parse_line("DATA 1 2,1.5,-3,1E300,.", NULL);
    data = &line->stmts.first->src.data;
    TEST(data->count == 5);
    const ast_known_number* number = &data->items[0].number;
    TEST(number->value == 12.0 && number->int_val.good && number->int_val.got_value);
    TEST(number->int_val.value == 12 && number->int_val.min_value == 12 && number->int_val.max_value == 12);
    number = &data->items[1].number;
    TEST(number->value == 1.5 && !number->int_val.good);
    number = &data->items[2].number;
    TEST(number->int_val.good && number->int_val.value == -3);
    number = &data->items[3].number;
    TEST(number->value == 1E300 && !number->int_val.good);
    number = &data->items[4].number;
    TEST(number->int_val.good && number->int_val.value == 0);
    ast_free_line(line);

    parse_error_check("DATA \"AB\"CD",
        "         ^\nerror: ',' or the end of the statement expected after a quoted DATA item\n");
    parse_error_check("DATA \"\xFF\"", "      ^\nerror: String is not valid UTF-8\n");
}


// Precedence and associativity, as on the C64
static void test_operators(void)
{
    parse_check("A=1+2*3", "LET(A, add(1, mul(2, 3)))");
    parse_check("A=(1+2)*3", "LET(A, mul(add(1, 2), 3))");
    parse_check("A=((1))", "LET(A, 1)");
    parse_check("A=1-2-3", "LET(A, sub(sub(1, 2), 3))");
    parse_check("A=8/4/2", "LET(A, div(div(8, 4), 2))");
    parse_check("A=2^3^2", "LET(A, power(power(2, 3), 2))");
    parse_check("A=2*3^2", "LET(A, mul(2, power(3, 2)))");
    parse_check("A=-2^2", "LET(A, unary_minus(power(2, 2)))");
    parse_check("A=-2*3", "LET(A, mul(unary_minus(2), 3))");
    parse_check("A=2*-3", "LET(A, mul(2, unary_minus(3)))");
    parse_check("A=2^-3", "LET(A, power(2, unary_minus(3)))");
    parse_check("A=--2", "LET(A, unary_minus(unary_minus(2)))");
    parse_check("A=+2", "LET(A, unary_plus(2))");
    parse_check("A=1-+2", "LET(A, sub(1, unary_plus(2)))");
    parse_check("A=NOT 1", "LET(A, NOT(1))");
    parse_check("A=NOT A=B", "LET(A, NOT(eq(A, B)))");
    parse_check("A=NOT 1+2", "LET(A, NOT(add(1, 2)))");
    parse_check("A=NOT A AND B", "LET(A, AND(NOT(A), B))");
    parse_check("A=1+NOT 2", "LET(A, add(1, NOT(2)))");
    parse_check("A=1 AND 2 OR 3", "LET(A, OR(AND(1, 2), 3))");
    parse_check("A=1 OR 2 AND 3", "LET(A, OR(1, AND(2, 3)))");
    parse_check("A=1<2 AND 3>4", "LET(A, AND(lt(1, 2), gt(3, 4)))");
    parse_check("A=1+2<3*4", "LET(A, lt(add(1, 2), mul(3, 4)))");
    parse_check("A=1<2<3", "LET(A, lt(lt(1, 2), 3))");
    parse_check("A=-B(1)", "LET(A, unary_minus(B(1)))");

    parse_error_check("A=1+", "    ^\nerror: Syntax error\n");
    parse_error_check("A=(1", "    ^\nerror: Syntax error\n");
    parse_error_check("A=1)", "   ^\nerror: ':' or end of line expected\n");
    parse_error_check("A=*2", "  ^\nerror: Syntax error\n");
    parse_error_check("A=1 2 +", "       ^\nerror: Syntax error\n");
}


// Relational operators: any combination of '<', '=' and '>', each once. The
// unusual forms give a warning
static void test_relational(void)
{
    parse_check("A=B<C", "LET(A, lt(B, C))");
    parse_check("A=B=C", "LET(A, eq(B, C))");
    parse_check("A=B>C", "LET(A, gt(B, C))");
    parse_check("A=B<=C", "LET(A, le(B, C))");
    parse_check("A=B>=C", "LET(A, ge(B, C))");
    parse_check("A=B<>C", "LET(A, ne(B, C))");
    parse_check("A=B< >C", "LET(A, ne(B, C))");

    parse_warning_check("A=B=<C", "LET(A, le(B, C))",
        "A=B=<C\n   ^\nwarning: '=<' is an unusual way to write '<='\n");
    parse_warning_check("A=B=>C", "LET(A, ge(B, C))",
        "A=B=>C\n   ^\nwarning: '=>' is an unusual way to write '>='\n");
    parse_warning_check("A=B><C", "LET(A, ne(B, C))",
        "A=B><C\n   ^\nwarning: '><' is an unusual way to write '<>'\n");
    parse_warning_check("A=B> <C", "LET(A, ne(B, C))",
        "A=B> <C\n   ^\nwarning: '><' is an unusual way to write '<>'\n");
    parse_warning_check("10 A=B><C", "10 LET(A, ne(B, C))",
        "10 A=B><C\n      ^\nLINE 10: warning: '><' is an unusual way to write '<>'\n");
    parse_warning_check("A=B<=>C", "LET(A, always_true(B, C))",
        "A=B<=>C\n   ^\nwarning: '<=>' is always true\n");
    parse_warning_check("A=B>=<C", "LET(A, always_true(B, C))",
        "A=B>=<C\n   ^\nwarning: '>=<' is always true\n");
    parse_warning_check("A=B><C AND C=<D", "LET(A, AND(ne(B, C), le(C, D)))",
        "A=B><C AND C=<D\n   ^\nwarning: '><' is an unusual way to write '<>'\n"
        "A=B><C AND C=<D\n            ^\nwarning: '=<' is an unusual way to write '<='\n");

    parse_error_check("A=B<<C", "    ^\nerror: Syntax error\n");
    parse_error_check("A=B==C", "    ^\nerror: Syntax error\n");
    parse_error_check("A=B<=<C", "     ^\nerror: Syntax error\n");
}


// Strings in expressions
static void test_strings(void)
{
    parse_check("A$=B$+\"X\"+C$", "LET(A$, concat(concat(B$, \"X\"), C$))");
    parse_check("A$=\"\"", "LET(A$, \"\")");
    parse_check("A$=\"AB", "LET(A$, \"AB\")");
    parse_check("A$=\"A:B\"", "LET(A$, \"A:B\")");
    parse_check("A$=\"\xC3\xA6\xC3\xB8\xC3\xA5\"", "LET(A$, \"\xC3\xA6\xC3\xB8\xC3\xA5\")");
    parse_check("A=\"A\"<\"B\"", "LET(A, lt(\"A\", \"B\"))");
    parse_check("A=A$=B$", "LET(A, eq(A$, B$))");
    parse_check("A$=+B$", "LET(A$, unary_plus(B$))");

    parse_error_check("A$=\"X\"+1", "       ^\nerror: Type mismatch: string expected\n");
    parse_error_check("A=1+\"X\"", "    ^\nerror: Type mismatch: number expected\n");
    parse_error_check("A=\"X\"*2", "  ^\nerror: Type mismatch: number expected\n");
    parse_error_check("A=\"X\"-\"Y\"", "  ^\nerror: Type mismatch: number expected\n");
    parse_error_check("A=1<\"X\"", "    ^\nerror: Type mismatch: number expected\n");
    parse_error_check("A=\"X\"<1", "      ^\nerror: Type mismatch: string expected\n");
    parse_error_check("A=-\"X\"", "   ^\nerror: Type mismatch: number expected\n");
    parse_error_check("A=NOT \"X\"", "      ^\nerror: Type mismatch: number expected\n");
    parse_error_check("A=\"X\" AND 1", "  ^\nerror: Type mismatch: number expected\n");
    // The '^' is under the bad sequence; each bad byte counts as one column
    parse_error_check("A$=\"\xFF\"", "    ^\nerror: String is not valid UTF-8\n");
    parse_error_check("A$=\"\xC3\xA6x\xFFy\"", "      ^\nerror: String is not valid UTF-8\n");
    parse_error_check("DATA AB\xC3", "       ^\nerror: String is not valid UTF-8\n");
}


// Numbers, π and the integer values recorded for them
static void test_numbers(void)
{
    parse_check("A=1.5", "LET(A, 1.5)");
    parse_check("A=1 2 3", "LET(A, 123)");
    parse_check("A=1E3", "LET(A, 1000)");
    parse_check("A=.", "LET(A, 0)");
    parse_check("A=5.", "LET(A, 5)");
    parse_check("A=1E", "LET(A, 1)");
    parse_check("A=1E+", "LET(A, 1)");
    parse_check("A=1E-400", "LET(A, 0)");
    parse_error_check("A=1E400", "  ^\nerror: Overflow: the number is too large\n");

    const ast_expr* expr = parsed_expr("42");
    TEST(expr->tag == e_number);
    TEST(expr->known.number.value == 42.0);
    TEST(expr->known.number.int_val.good);
    TEST(expr->known.number.int_val.got_value);
    TEST(expr->known.number.int_val.value == 42);
    TEST(expr->known.number.int_val.min_value == 42);
    TEST(expr->known.number.int_val.max_value == 42);

    expr = parsed_expr(".");
    TEST(expr->known.number.int_val.good && expr->known.number.int_val.value == 0);
    expr = parsed_expr("1E");
    TEST(expr->known.number.int_val.good && expr->known.number.int_val.value == 1);
    expr = parsed_expr("2.0");
    TEST(expr->known.number.int_val.good && expr->known.number.int_val.value == 2);
    expr = parsed_expr("1E18");
    TEST(expr->known.number.int_val.good && expr->known.number.int_val.value == 1000000000000000000);
    expr = parsed_expr("9223372036854775807");
    TEST(expr->known.number.int_val.good && expr->known.number.int_val.value == INTEGER_MAX);

    expr = parsed_expr("1.5");
    TEST(!expr->known.number.int_val.good);
    TEST(expr->known.number.value == 1.5);
    expr = parsed_expr("9223372036854775808");
    TEST(!expr->known.number.int_val.good);
    TEST(expr->known.number.value == 9223372036854775808.0);
    expr = parsed_expr("99999999999999999999");
    TEST(!expr->known.number.int_val.good);
    TEST(expr->known.number.value == 1E20);
    expr = parsed_expr("1E300");
    TEST(!expr->known.number.int_val.good);
    TEST(expr->known.number.value == 1E300);

    expr = parsed_expr("\xCF\x80");       // π in UTF-8
    TEST(expr->tag == e_number);
    TEST(!expr->known.number.int_val.good);
    TEST(expr->known.number.value > 3.14159265 && expr->known.number.value < 3.14159266);
    TEST(expr->known.number.got_value);
    expr = parsed_expr("@");
    TEST(expr->tag == e_number);
    TEST(expr->known.number.got_value);
    TEST(expr->known.number.value > 3.14159265 && expr->known.number.value < 3.14159266);
}


// Built-in functions with their arguments
static void test_functions(void)
{
    parse_check("A=ABS(X)", "LET(A, ABS(X))");
    parse_check("A=ASC(\"A\")", "LET(A, ASC(\"A\"))");
    parse_check("A=ATN(X)", "LET(A, ATN(X))");
    parse_check("A$=CHR$(65)", "LET(A$, CHR$(65))");
    parse_check("A=COS(X)", "LET(A, COS(X))");
    parse_check("A=EXP(X)", "LET(A, EXP(X))");
    parse_check("A=FRE(0)", "LET(A, FRE(0))");
    parse_check("A=FRE(\"\")", "LET(A, FRE(\"\"))");
    parse_check("A=INT(X)", "LET(A, INT(X))");
    parse_check("A$=LEFT$(B$,1)", "LET(A$, LEFT$(B$, 1))");
    parse_check("A=LEN(B$)", "LET(A, LEN(B$))");
    parse_check("A=LOG(X)", "LET(A, LOG(X))");
    parse_check("A$=MID$(B$,2)", "LET(A$, MID$(B$, 2))");
    parse_check("A$=MID$(B$,2,3)", "LET(A$, MID$(B$, 2, 3))");
    parse_check("A=PEEK(1)", "LET(A, PEEK(1))");
    parse_check("A=POS(0)", "LET(A, POS(0))");
    parse_check("A$=RIGHT$(B$,1)", "LET(A$, RIGHT$(B$, 1))");
    parse_check("A=RND(1)", "LET(A, RND(1))");
    parse_check("A=SGN(X)", "LET(A, SGN(X))");
    parse_check("A=SIN(X)", "LET(A, SIN(X))");
    parse_check("A=SQR(X)", "LET(A, SQR(X))");
    parse_check("A$=STR$(1)", "LET(A$, STR$(1))");
    parse_check("A$=ENV$(\"HOME\")", "LET(A$, ENV$(\"HOME\"))");
    parse_check("A=TAN(X)", "LET(A, TAN(X))");
    parse_check("A=USR(1)", "LET(A, USR(1))");
    parse_check("A=VAL(\"1\")", "LET(A, VAL(\"1\"))");
    parse_check("A=SIN (X)", "LET(A, SIN(X))");
    parse_check("A=SIN(COS(X)+1)", "LET(A, SIN(add(COS(X), 1)))");

    parse_error_check("A=SIN", "     ^\nerror: Syntax error\n");
    parse_error_check("A=SIN()", "      ^\nerror: Syntax error\n");
    parse_error_check("A=SIN(1,2)", "       ^\nerror: Syntax error\n");
    parse_error_check("A=SIN(\"X\")", "      ^\nerror: Type mismatch: number expected\n");
    parse_error_check("A=LEN(1)", "      ^\nerror: Type mismatch: string expected\n");
    parse_error_check("A$=MID$(B$)", "          ^\nerror: Syntax error\n");
    parse_error_check("A$=MID$(B$,1,2,3)", "              ^\nerror: Syntax error\n");
    parse_error_check("A$=LEFT$(1,1)", "         ^\nerror: Type mismatch: string expected\n");
    parse_error_check("A=FRE()", "      ^\nerror: Syntax error\n");
}


// The result types of expressions and the types of variables
static void test_types(void)
{
    TEST(result_of("1") == r_number);
    TEST(result_of("1.5") == r_number);
    TEST(result_of("\"X\"") == r_string);
    TEST(result_of("A") == r_number);
    TEST(result_of("A%") == r_number);
    TEST(result_of("A$") == r_string);
    TEST(result_of("A(1)") == r_number);
    TEST(result_of("A%(1)") == r_number);
    TEST(result_of("A$(1)") == r_string);
    TEST(result_of("(A$)") == r_string);
    TEST(result_of("FN F(1)") == r_number);

    TEST(result_of("-1") == r_number);
    TEST(result_of("+1") == r_number);
    TEST(result_of("+\"X\"") == r_string);
    TEST(result_of("NOT 1") == r_number);
    TEST(result_of("1+2") == r_number);
    TEST(result_of("\"X\"+\"Y\"") == r_string);
    TEST(result_of("1-2") == r_number);
    TEST(result_of("1*2") == r_number);
    TEST(result_of("1/2") == r_number);
    TEST(result_of("1^2") == r_number);
    TEST(result_of("1<2") == r_number);
    TEST(result_of("\"X\"<\"Y\"") == r_number);
    TEST(result_of("\"X\"=\"Y\"") == r_number);
    TEST(result_of("1<=>2") == r_number);
    TEST(result_of("\"X\"<=>\"Y\"") == r_number);
    TEST(result_of("1 AND 2") == r_number);
    TEST(result_of("1 OR 2") == r_number);

    TEST(result_of("ABS(1)") == r_number);
    TEST(result_of("ASC(\"A\")") == r_number);
    TEST(result_of("ATN(1)") == r_number);
    TEST(result_of("CHR$(65)") == r_string);
    TEST(result_of("COS(1)") == r_number);
    TEST(result_of("EXP(1)") == r_number);
    TEST(result_of("FRE(1)") == r_number);
    TEST(result_of("INT(1)") == r_number);
    TEST(result_of("LEFT$(\"A\",1)") == r_string);
    TEST(result_of("LEN(\"A\")") == r_number);
    TEST(result_of("LOG(1)") == r_number);
    TEST(result_of("MID$(\"A\",1)") == r_string);
    TEST(result_of("PEEK(1)") == r_number);
    TEST(result_of("POS(1)") == r_number);
    TEST(result_of("RIGHT$(\"A\",1)") == r_string);
    TEST(result_of("RND(1)") == r_number);
    TEST(result_of("SGN(1)") == r_number);
    TEST(result_of("SIN(1)") == r_number);
    TEST(result_of("SQR(1)") == r_number);
    TEST(result_of("STR$(1)") == r_string);
    TEST(result_of("ENV$(\"X\")") == r_string);
    TEST(result_of("TAN(1)") == r_number);
    TEST(result_of("USR(1)") == r_number);
    TEST(result_of("VAL(\"1\")") == r_number);

    // One variable of each of the six kinds, with the normalized names
    static const struct {
        varref_type type;
        result_type result;
        const char* normalized;
    } kinds[] = {
        { v_float,         r_number, "AB" },
        { v_integer,       r_number, "AB" },
        { v_string,        r_string, "AB" },
        { v_float_array,   r_number, "A" },
        { v_integer_array, r_number, "A" },
        { v_string_array,  r_string, "A" },
    };
    ast_line* line = parse_line("DIM abc,ab%,AbX$,a(1),A%(1,2),a$(3)", NULL);
    const ast_stmt* stmt = line->stmts.first;
    TEST(stmt->param.count == elements(kinds));
    for (size_t i = 0; i < stmt->param.count && i < elements(kinds); ++i) {
        const ast_expr* var = stmt->param.items[i];
        TEST(var->tag == e_varref);
        TEST(var->src.varref.type == kinds[i].type);
        TEST(var->result == kinds[i].result);
        TEST(equals_rz(var->src.varref.normalized->text, kinds[i].normalized));
    }
    TEST(equals_rz(stmt->param.items[0]->src.varref.used_name->text, "abc"));
    TEST(stmt->param.items[4]->arguments.count == 2);
    ast_free_line(line);
}


// TI, TI$ and ST are reserved variables, also by a longer name, as only two
// characters count; TI%, ST$ and arrays are plain variables. Only TI$ can be
// set, by LET, and none of them can be used where a variable is set
static void test_reserved(void)
{
    parse_check("PRINT TI;TIME;TI$;ST;TI%;ST$;TI(1)",
                "PRINT(TI, semicolon, TI, semicolon, TI$, semicolon, ST, semicolon, TI%, "
                "semicolon, ST$, semicolon, TI(1))");
    parse_check("TI$=\"123456\"", "LET(TI$, \"123456\")");
    parse_check("LET TIME$=A$", "LET(TI$, A$)");
    parse_error_check("TI=5", "^\nerror: TI is a reserved variable, so it cannot be set\n");
    parse_error_check("LET ST=1", "    ^\nerror: ST is a reserved variable, so it cannot be set\n");
    parse_check("READ A,TI$", "READ(A, TI$)");
    parse_check("INPUT TI$:GET TI$", "INPUT(TI$): GET(TI$)");
    parse_error_check("READ A,TI",
        "       ^\nerror: TI is a reserved variable, so it cannot be used here\n");
    parse_error_check("NEXT ST",
        "     ^\nerror: ST is a reserved variable, so it cannot be used here\n");
    parse_error_check("FOR TI=1 TO 2",
        "    ^\nerror: TI is a reserved variable, so it cannot be the variable of FOR\n");
    parse_error_check("DEF FN A(ST)=1",
        "         ^\nerror: ST is a reserved variable, so it cannot be a parameter\n");
}


// LIST shows keywords in full and in upper case, and names and numbers in
// upper case. Spaces are kept, but not after the line number or at the end.
// Strings, REM and DATA are as written
static void test_listing(void)
{
    list_check("10  print a$;\"x{clr}y \"", "PRINT A$;\"x{clr}y \"");
    list_check("20 ?1e5:goto10", "PRINT1E5:GOTO10");
    list_check("030 for i=1to 9 step 2:next", "FOR I=1TO 9 STEP 2:NEXT");
    list_check("40 rem hello  , there?  ", "REM hello  , there?");
    list_check("50 data abc, \"d e\" ,1:print", "DATA abc, \"d e\" ,1:PRINT");
    list_check("60 a b=@*2:c=\xCF\x80", "A B=\xCF\x80*2:C=\xCF\x80");
    list_check("70 if a then 10:go to 20", "IF A THEN 10:GO TO 20");
    list_check("80 print tab(3);spc( 2);ti$;fn f(x)", "PRINT TAB(3);SPC( 2);TI$;FN F(X)");
    list_check("print 1", "PRINT 1");
}


// Characters the lexer does not know are named in the error. Only for
// tests, '!' can be the expression e_test
static void test_bad_characters(void)
{
    parse_error_check("A=!", "  ^\nerror: Unexpected character '!'\n");
    parser.parse.test_syntax = true;
    parse_check("A=!+1", "LET(A, add(test, 1))");
    parse_error_check("A=&", "  ^\nerror: Unexpected character '&'\n");
    parser.parse.test_syntax = false;
    parse_error_check("A='", "  ^\nerror: Unexpected character '''\n");
    parse_error_check("[", "^\nerror: Unexpected character '['\n");
    parse_error_check("A=\xC3\xA6", "  ^\nerror: Unexpected character '\xC3\xA6'\n");
    parse_error_check("A=\x07", "  ^\nerror: Control character 7 is not allowed here\n");
    parse_error_check("A=\xFF", "  ^\nerror: Not valid UTF-8\n");
    parse_error_check("A=1'", "   ^\nerror: ':' or end of line expected\n");
}


// The position given for errors counts code points, so '^' is placed right
// after characters that take more than one byte
static void test_error_position(void)
{
    parse_error_check("A$=\"\xC3\xA6\"+1", "       ^\nerror: Type mismatch: string expected\n");
    parse_error_check("\tA=", "\t  ^\nerror: Syntax error\n");
}


// Tests of parse.c
// Every statement and expression knows its line, and where in it it begins
static void test_positions(void)
{
    ast_line* line = parse_line("10 PRINT 1: IF X THEN 20: GOTO 30", NULL);
    const ast_stmt* print = line->stmts.first;
    const ast_stmt* if_stmt = print->next;
    const ast_stmt* then_goto = if_stmt->src.body.first;
    const ast_stmt* body_goto = then_goto->next;
    TEST(print->line == line && print->source_pos == 3);
    TEST(print->param.items[0]->line == line);
    TEST(print->param.items[0]->source_pos == 9);
    TEST(if_stmt->line == line && if_stmt->source_pos == 12);
    TEST(if_stmt->param.items[0]->source_pos == 15);
    TEST(then_goto->line == line && then_goto->source_pos == 22);
    TEST(then_goto->param.items[0]->source_pos == 22);
    TEST(body_goto->source_pos == 26);
    TEST(body_goto->param.items[0]->source_pos == 31);
    ast_free_line(line);
    TEST(ast.build.line == NULL);
}


// Dump the lines of ast.current, one per line
static const char* dump_prog(char_buffer* out)
{
    cbuf_clear(out);
    for (size_t i = 0; i < ast.current->lines.count; ++i) {
        ast_dump_line(out, ast.current->lines.items[i]);
        cbuf_putc(out, '\n');
    }
    return cbuf_getz(out);
}


// Parse 'text' into a new ast.current, which must fail, and test if exactly
// 'expect' is written
static bool parse_lines_fails(const char* text, const char* expect)
{
    ast.current = ast_new_prog(ustr_get_z("PROG"), ustr_get_z("prog.bas"));
    cbuf_clear(&written);
    jmp_buf here;
    jmp_buf* outer = common.on_error;
    common.on_error = &here;
    common.interactive = true;
    if (setjmp(here) == 0) {
        parse_lines(text, NULL);
        common.interactive = false;
        common.on_error = outer;
        ast_free_prog(ast.current);
        return false;
    }
    common.interactive = false;
    common.on_error = outer;
    parser_recover();
    ast_free_prog(ast.current);
    ast.current = NULL;
    return report(text, expect, cbuf_getz(&written));
}


// Whole programs: lines may end with "\r\n", "\n" or "\r", empty lines are
// skipped, and line numbers must increase
static void test_prog(void)
{
    char_buffer out;
    cbuf_init(&out, 0);

    ast.current = ast_new_prog(ustr_get_z("PROG"), ustr_get_z("prog.bas"));
    cbuf_clear(&written);
    parse_lines("10 GOTO 20\n\n20 PRINT\r\n   \n30 DATA 1,2\r40 END", NULL);
    TEST(equals_zz(cbuf_getz(&written), ""));
    TEST(equals_zz(dump_prog(&out),
        "10 GOTO(#20)\n20 PRINT\n30 DATA(\"1\"=1, \"2\"=2)\n40 END\n"));
    ast_free_prog(ast.current);
    ast.current = NULL;

    // The lines are written with the messages, as they are not on the screen
    TEST(parse_lines_fails("10 END\n10 END",
        "10 END\n^\nprog.bas:10: error: Line 10 appears twice\n"));
    TEST(parse_lines_fails("20 END\n10 END",
        "10 END\n^\nprog.bas:10: error: Line 10 comes after line 20; line numbers must increase\n"));
    TEST(parse_lines_fails("10 END\nPRINT",
        "PRINT\n^\nerror: Line number missing in prog.bas, after line 10\n"));
    TEST(parse_lines_fails("10 END\n20 PRINT 1+",
        "20 PRINT 1+\n           ^\nLINE 20: error: Syntax error\n"));

    cbuf_free(&out);
}


// Write 'size' bytes of 'data' to the file 'name' in TEST_DIR, and return its
// path in 'path'. A test that fails leaves the file for inspection
static const char* write_test_file(char_buffer* path, const char* name,
                                   const void* data, size_t size)
{
    cbuf_clear(path);
    cbuf_putz(path, TEST_DIR);
    cbuf_putz(path, name);
    io_file file;
    io_open(&file, cbuf_getz(path), io_write_bin);
    io_write(&file, data, size);
    io_close(&file);
    return cbuf_getz(path);
}


// Parse the program 'name' as LOAD would find it in TEST_DIR, analyse it if
// 'analysis', and test that it dumps as 'expect' with exactly 'messages'
// written. The program is left in ast.current
static bool prog_is(const char* name, bool analysis, const char* expect,
                       const char* messages)
{
    file_spec spec;
    TEST(fspec_parse(&spec, range_z(name)) == fspec_ok);
    cbuf_clear(&written);
    TEST(parse_prog(&spec, range_z(TEST_DIR), NULL) == ast.current);
    TEST(ast.current != NULL);
    if (analysis) {
        resolve_lines(ast.current);
        collect_data(ast.current);
    }
    ast_check_prog(ast.current, analysis);
    char_buffer out;
    cbuf_init(&out, 0);
    ast_dump_prog(&out, ast.current, analysis);
    bool ok = report(name, expect, cbuf_getz(&out))
           && report(name, messages, cbuf_getz(&written));
    cbuf_free(&out);
    return ok;
}


// A program from parse_prog(), analysed: line numbers in ON, THEN, GOSUB
// and RUN are resolved, those of LIST are not; DATA right after THEN is not
// read, but DATA later in the body of IF is
static void test_parse_prog(void)
{
    static const char text[] =
        "10 ON X GOTO 20,40\n"
        "20 IF X THEN 10\n"
        "30 IF X THEN DATA 1\n"
        "40 IF X THEN PRINT: DATA 2,\"THREE\"\n"
        "50 GOSUB 99: RUN 30: LIST 10-200\n"
        "60 DATA 4\n";
    char_buffer path;
    cbuf_init(&path, 0);
    write_test_file(&path, "chain.bas", text, sizeof(text) - 1);

    // A CBM name is found in lower case with .bas
    TEST(prog_is("CHAIN", true,
        "PROGRAM CHAIN from " TEST_DIR "chain.bas\n"
        "10 ON_GOTO(X, #20, #40)  [jumped to 1 time]\n"
        "20 IF(X) {GOTO(#10)}  [jumped to 1 time]\n"
        "30 IF(X) {nop}  [jumped to 1 time]\n"
        "40 IF(X) {PRINT: DATA(\"2\"=2, \"THREE\")}  [jumped to 1 time]\n"
        "50 GOSUB(#99): RUN(#30): LIST(#10, #200)  [missing #99]\n"
        "60 DATA(\"4\"=4)\n"
        "DATA \"2\" in 40, \"THREE\" in 40, \"4\" in 60\n",
        "30 IF X THEN DATA 1\n"
        "             ^\n"
        TEST_DIR "chain.bas:30: warning: DATA right after THEN is never read, as on the C64\n"
        "50 GOSUB 99: RUN 30: LIST 10-200\n"
        "         ^\n"
        TEST_DIR "chain.bas:50: warning: Line 99 does not exist\n"));
    TEST(equals_zz(ast.current->name->text.str, "CHAIN"));
    TEST(ast.current->lines.count == 6);
    ast_free_prog(ast.current);
    ast.current = NULL;

    io_remove(cbuf_getz(&path));
    cbuf_free(&path);
}


// A program saved on a Commodore 64 is decrunched before it is parsed, and
// one that is not found gives NULL
static void test_parse_prg(void)
{
    // 10 GOTO 10
    static const unsigned char prg[] = {
        0x01, 0x08,
        0x09, 0x08, 10, 0, 0x89, '1', '0', 0,
        0, 0,
    };
    char_buffer path;
    cbuf_init(&path, 0);
    write_test_file(&path, "loop.prg", prg, sizeof(prg));
    TEST(prog_is("LOOP", true,
        "PROGRAM LOOP from " TEST_DIR "loop.prg\n"
        "10 GOTO(#10)  [jumped to 1 time]\n"
        "DATA\n",
        ""));
    ast_free_prog(ast.current);
    ast.current = NULL;
    io_remove(cbuf_getz(&path));

    ast_prog* current = ast.current;
    file_spec spec;
    TEST(fspec_parse(&spec, range_z("NOTHERE")) == fspec_ok);
    TEST(parse_prog(&spec, range_z(TEST_DIR), NULL) == NULL);
    TEST(ast.current == current);
    cbuf_free(&path);
}


// An error in a program from parse_prog() names the file. Even in
// interactive mode, the line is written, as it is not on the screen. The
// program loaded so far is ast.current until parser_recover() frees it
static void test_parse_prog_error(void)
{
    static const char text[] = "20 END\n10 END\n";
    static char_buffer path;
    cbuf_init(&path, 0);
    write_test_file(&path, "order.bas", text, sizeof(text) - 1);

    static file_spec spec;
    TEST(fspec_parse(&spec, range_z("ORDER")) == fspec_ok);
    cbuf_clear(&written);
    jmp_buf here;
    jmp_buf* outer = common.on_error;
    common.on_error = &here;
    common.interactive = true;
    if (setjmp(here) == 0) {
        parse_prog(&spec, range_z(TEST_DIR), NULL);
        TEST(false);    // Not reached
    }
    common.interactive = false;
    common.on_error = outer;
    TEST(parser.parse.prog == ast.current && ast.current != NULL);
    TEST(equals_zz(ast.current->name->text.str, "ORDER"));
    TEST(ast.current->lines.count == 1);
    parser_recover();
    TEST(ast.current == NULL && parser.parse.prog == NULL && !parser.parse.prog_text);
    TEST(report("ORDER",
        "10 END\n"
        "^\n"
        TEST_DIR "order.bas:10: error: Line 10 comes after line 20; line numbers must increase\n",
        cbuf_getz(&written)));

    io_remove(cbuf_getz(&path));
    cbuf_free(&path);
}


// Names for --args: one identifier, in any case, with no keyword in it
static void test_is_name(void)
{
    TEST(parse_is_name("AR"));
    TEST(parse_is_name("args"));
    TEST(parse_is_name("A1"));
    TEST(parse_is_name("X"));
    TEST(!parse_is_name(""));
    TEST(!parse_is_name("1A"));
    TEST(!parse_is_name("A R"));
    TEST(!parse_is_name("AR$"));
    TEST(!parse_is_name("TOTAL"));
    TEST(!parse_is_name("total"));
    TEST(!parse_is_name("FNX"));
}


void test_parse(void)
{
    cbuf_init(&written, 0);
    msg_capture(&written);

    test_lines();
    test_simple_stmts();
    test_assignment();
    test_variable_lists();
    test_input();
    test_print();
    test_for_next();
    test_def_fn();
    test_typed_stmts();
    test_jumps();
    test_if();
    test_data();
    test_operators();
    test_relational();
    test_strings();
    test_numbers();
    test_functions();
    test_types();
    test_reserved();
    test_listing();
    test_bad_characters();
    test_error_position();
    test_positions();
    test_prog();
    test_is_name();
    test_parse_prog();
    test_parse_prg();
    test_parse_prog_error();

    ast_free_line(kept_line);
    kept_line = NULL;
    msg_release();
    cbuf_free(&written);
}
