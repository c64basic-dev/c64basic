#include <analysis.h>
#include <ast.h>
#include <common.h>
#include <compiler/codegen.h>
#include <parser.h>
#include <runtime.h>
#include <testing.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "test_compiler.h"


// Messages are written here during the tests
static char_buffer written;


// The generated code is written here
static char_buffer code;


// Parse 'source' as the program ast.current, freeing any before it, and run
// all analysis
static void build(const char* source)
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
    analyse_integers(&ast.current, 1);
}


// Whether the code generated for 'source' with 'options' is 'expect'
static bool generates_with(const char* source, const codegen_options* options,
                           const char* expect)
{
    build(source);
    cbuf_clear(&code);
    generate_c(&code, ast.current, options);
    const char* got = cbuf_getz(&code);
    if (!equals_zz(got, expect)) {
        fprintf(stderr, "expected:\n%sgot:\n%s", expect, got);
        return false;
    }
    return true;
}


// Whether the code generated for 'source' is 'expect'
static bool generates(const char* source, const char* expect)
{
    return generates_with(source, NULL, expect);
}


// Whether generating code for 'source' with 'options' fails with exactly
// 'expect'
static bool fails_with(const char* source, const codegen_options* options, const char* expect)
{
    build(source);
    cbuf_clear(&code);
    cbuf_clear(&written);
    jmp_buf here;
    jmp_buf* outer = common.on_error;
    common.on_error = &here;
    common.interactive = true;
    bool failed = false;
    if (setjmp(here) == 0) {
        generate_c(&code, ast.current, options);
    } else {
        failed = true;
    }
    common.interactive = false;
    common.on_error = outer;
    const char* got = cbuf_getz(&written);
    bool ok = failed && equals_zz(got, expect) && cbuf_getr(&code).len == 0;
    if (!ok) {
        fprintf(stderr, "expected: %s\ngot:      %s\n", expect, failed ? got : "no error");
    }
    return ok;
}


// Whether generating code for 'source' fails with exactly 'expect'
static bool fails(const char* source, const char* expect)
{
    return fails_with(source, NULL, expect);
}


// The first milestone: FOR loops, a jump out of the inner one, IF and PRINT
static void test_milestone(void)
{
    TEST(generates(
        "10 FOR I=3 TO 50\n"
        "20 UP = I / 2\n"
        "30 FOR J=2 TO UP\n"
        "40 IF I/J=INT(I/J) THEN 70\n"
        "50 NEXT J\n"
        "60 PRINT I;\n"
        "70 NEXT I\n"
        "80 PRINT\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "\n"
        "static integer b_limit_0;\n"
        "static integer b_step_0;\n"
        "static floating b_limit_1;\n"
        "static floating b_step_1;\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    integer b_f_I = 0; (void)b_f_I;\n"
        "    floating b_f_UP = 0.0; (void)b_f_UP;\n"
        "    integer b_f_J = 0; (void)b_f_J;\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 FOR I=3 TO 50\n"
        "    b_f_I = 3;\n"
        "    {\n"
        "        integer b_limit = 50;\n"
        "        integer b_step = 1;\n"
        "        b_limit_0 = b_limit;\n"
        "        b_step_0 = b_step;\n"
        "    }\n"
        "    // on to the next block\n"
        "\n"
        "b_B1:\n"
        "    // 20 UP = I / 2\n"
        "    b_f_UP = ((floating)b_f_I / 2.0);\n"
        "    // 30 FOR J=2 TO UP\n"
        "    b_f_J = 2;\n"
        "    {\n"
        "        floating b_limit = b_f_UP;\n"
        "        floating b_step = 1.0;\n"
        "        b_limit_1 = b_limit;\n"
        "        b_step_1 = b_step;\n"
        "    }\n"
        "    // on to the next block\n"
        "\n"
        "b_B2:\n"
        "    // 40 IF I/J=INT(I/J) THEN 70\n"
        "    if (!((b_f_I % b_f_J) == 0)) goto b_B4;\n"
        "\n"
        "    // 40 IF I/J=INT(I/J) THEN 70\n"
        "    goto b_B6;\n"
        "\n"
        "b_B4:\n"
        "    // 50 NEXT J\n"
        "    b_f_J = (integer)rt_step((floating)b_f_J, b_step_1, 50);\n"
        "    if ((floating)b_f_J <= b_limit_1) goto b_B2;\n"
        "    // on to the next block\n"
        "\n"
        "    // 60 PRINT I;\n"
        "    print_number(rt_out, (floating)b_f_I);\n"
        "    // on to the next block\n"
        "\n"
        "b_B6:\n"
        "    // 70 NEXT I\n"
        "    b_f_I += b_step_0;\n"
        "    if (b_f_I <= b_limit_0) goto b_B1;\n"
        "    // on to the next block\n"
        "\n"
        "    // 80 PRINT\n"
        "    print_newline(rt_out);\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// GOSUB and RETURN, a FOR at the end that NEXT may take back to the end,
// STEP, NEXT without a variable, IF with a body of its own, operators,
// functions and string literals
static void test_statements(void)
{
    TEST(generates(
        "10 GOSUB 30:PRINT \"A\\?\";-X^2:END\n"
        "30 IF X<>1 THEN X=SGN(-X)+(X>=2):RETURN\n"
        "40 FOR K=10 TO 1 STEP -1:NEXT:FOR L=1 TO 2\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "\n"
        "static floating b_limit_4;\n"
        "static floating b_step_4;\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    integer b_f_X = 0; (void)b_f_X;\n"
        "    integer b_f_K = 0; (void)b_f_K;\n"
        "    integer b_f_L = 0; (void)b_f_L;\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 GOSUB 30:PRINT \"A\\?\";-X^2:END\n"
        "    goto b_B2;\n"
        "\n"
        "b_B1:\n"
        "    // 10 GOSUB 30:PRINT \"A\\?\";-X^2:END\n"
        "    oputz(rt_out, \"A\\\\\\?\");\n"
        "    print_number(rt_out, (-rt_power((floating)b_f_X, 2.0, 10)));\n"
        "    print_newline(rt_out);\n"
        "    goto b_end;\n"
        "\n"
        "b_B2:\n"
        "    // 30 IF X<>1 THEN X=SGN(-X)+(X>=2):RETURN\n"
        "    if (!(b_f_X != 1)) goto b_B4;\n"
        "\n"
        "    // 30 IF X<>1 THEN X=SGN(-X)+(X>=2):RETURN\n"
        "    b_f_X = (integer)(rt_sgn((-(floating)b_f_X)) + (b_f_X >= 2 ? -1.0 : 0.0));\n"
        "    goto b_B1;\n"
        "\n"
        "b_B4:\n"
        "    // 40 FOR K=10 TO 1 STEP -1:NEXT:FOR L=1 TO 2\n"
        "    b_f_K = 10;\n"
        "    {\n"
        "        floating b_limit = 1.0;\n"
        "        floating b_step = (-1.0);\n"
        "        b_limit_4 = b_limit;\n"
        "        b_step_4 = b_step;\n"
        "    }\n"
        "    // on to the next block\n"
        "\n"
        "b_B5:\n"
        "    // 40 FOR K=10 TO 1 STEP -1:NEXT:FOR L=1 TO 2\n"
        "    b_f_K = (integer)rt_step((floating)b_f_K, b_step_4, 40);\n"
        "    if (rt_goes_on((floating)b_f_K, b_limit_4, b_step_4)) goto b_B5;\n"
        "    // on to the next block\n"
        "\n"
        "    // 40 FOR K=10 TO 1 STEP -1:NEXT:FOR L=1 TO 2\n"
        "    b_f_L = 1;\n"
        "    {\n"
        "        integer b_limit = 2;\n"
        "        integer b_step = 1;\n"
        "        rt_for_whole(&b_f_L, b_limit, b_step, 7, 40);\n"
        "    }\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// A program without lines, a comment that must not join the next line, and
// a program that never ends
static void test_small(void)
{
    TEST(generates("",
        "\n\n// The program prog.bas\n\n"
        "\n\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    return rt_end();\n"
        "}\n"));

    TEST(generates("10 GOTO 10:REM \\\n",
        "\n\n// The program prog.bas\n\n"
        "\n\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "b_B0:\n"
        "    // 10 GOTO 10:REM \\.\n"
        "    goto b_B0;\n"
        "\n"
        "    return rt_end();\n"
        "}\n"));
}


// #line: the code begins at the line given in the C file, the code of the
// program refers to its lines in the text, and what follows to the C file
// again. Here the C file begins with 99 lines of prelude
static void test_line_directives(void)
{
    codegen_options options = { "p\\x.c", 100, "prog.bas", NULL, true, NULL, false, NULL, 0, NULL, NULL, NULL, 0, { NULL, NULL, NULL } };
    TEST(generates_with("\n10 A=1\n20 RETURN\n", &options,
        "\n\n"
        "#line 103 \"p\\\\x.c\"\n"
        "// The program prog.bas\n\n"
        "\n\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    integer b_f_A = 0; (void)b_f_A;\n"
        "    int b_point;\n"
        "    rt_init(argc, argv);\n"
        "    rt_debug();\n"
        "\n"
        "    // 10 A=1\n"
        "#line 2 \"prog.bas\"\n"
        "    b_f_A = 1;\n"
        "    // 20 RETURN\n"
        "#line 3 \"prog.bas\"\n"
        "    b_point = rt_return(20);\n"
        "#line 3 \"prog.bas\"\n"
        "    goto b_dispatch;\n"
        "\n"
        "#line 124 \"p\\\\x.c\"\n"
        "b_dispatch:\n"
        "    switch (b_point) {\n"
        "    }\n"
        "    rt_error(NO_LINE_NUMBER, \"Bad point in the dispatch\");\n"
        "\n"
        "    return rt_end();\n"
        "}\n"));
}


// ON ... GOTO, with a case that goes to the next block and must still jump,
// STOP, and ON ... GOSUB last in the program, which returns to the end
static void test_on_stop(void)
{
    TEST(generates(
        "10 ON X GOTO 20,30\n"
        "20 STOP\n"
        "30 ON X GOSUB 20,30\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    integer b_f_X = 0; (void)b_f_X;\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 ON X GOTO 20,30\n"
        "    switch (rt_on((floating)b_f_X, 10)) {\n"
        "        case 1: goto b_B1;\n"
        "        case 2: goto b_B2;\n"
        "    }\n"
        "    // on to the next block\n"
        "\n"
        "b_B1:\n"
        "    // 20 STOP\n"
        "    rt_stop(20);\n"
        "    goto b_end;\n"
        "\n"
        "b_B2:\n"
        "    // 30 ON X GOSUB 20,30\n"
        "    switch (rt_on((floating)b_f_X, 30)) {\n"
        "        case 1: rt_gosub(3, 30); goto b_B1;\n"
        "        case 2: rt_gosub(3, 30); goto b_B2;\n"
        "    }\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// CLR and RUN call b_clr(), which sets every variable to 0 and clears the
// run-time state, and RUN then jumps to its line or the beginning. CONT goes
// on with itself for ever
static void test_run_clr_cont(void)
{
    TEST(generates(
        "10 A=1:CLR\n"
        "20 RUN 10\n"
        "30 RUN:CONT\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "\n"
        "\n"
        "static void b_clr(void)\n"
        "{\n"
        "    rt_clr();\n"
        "}\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    integer b_f_A = 0; (void)b_f_A;\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "b_B0:\n"
        "    // 10 A=1:CLR\n"
        "    b_f_A = 1;\n"
        "    b_clr();\n"
        "    b_f_A = 0.0;\n"
        "    // 20 RUN 10\n"
        "    b_clr();\n"
        "    b_f_A = 0.0;\n"
        "    goto b_B0;\n"
        "\n"
        "    // 30 RUN:CONT\n"
        "    b_clr();\n"
        "    b_f_A = 0.0;\n"
        "    goto b_B0;\n"
        "\n"
        "b_B2:\n"
        "    // 30 RUN:CONT\n"
        "    rt_cont();\n"
        "    goto b_B2;\n"
        "\n"
        "    return rt_end();\n"
        "}\n"));
}


// AND, OR and NOT of comparisons are done as in logic, with '|' and '!' in
// C; of other numbers, bit by bit by the run-time support
static void test_logic(void)
{
    TEST(generates(
        "10 IF A<1 OR NOT A>2 THEN A=A AND 3:A=NOT A\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    integer b_f_A = 0; (void)b_f_A;\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 IF A<1 OR NOT A>2 THEN A=A AND 3:A=NOT A\n"
        "    if (!((int)(b_f_A < 1) | (int)(!(b_f_A > 2)))) goto b_end;\n"
        "\n"
        "    // 10 IF A<1 OR NOT A>2 THEN A=A AND 3:A=NOT A\n"
        "    b_f_A = (integer)rt_and((floating)b_f_A, 3.0, 10);\n"
        "    b_f_A = (integer)rt_not((floating)b_f_A, 10);\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// Functions that may stop with an error, such as SQR and EXP, take the line;
// others, such as ABS and INT, are those of C, and RND is in the runtime
static void test_math(void)
{
    TEST(generates(
        "10 A=RND(1)\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    floating b_f_A = 0.0; (void)b_f_A;\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 A=RND(1)\n"
        "    b_f_A = rnd_basic(1.0);\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
    TEST(generates(
        "10 A=SQR(ABS(A))+EXP(INT(A))\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    floating b_f_A = 0.0; (void)b_f_A;\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 A=SQR(ABS(A))+EXP(INT(A))\n"
        "    b_f_A = rt_add(rt_sqr(fabs(b_f_A), 10), rt_exp(floor(b_f_A), 10), 10);\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// The comma, TAB( and SPC( of PRINT, and POS and FRE, whose argument may be
// a string literal, which is left out
static void test_print_spacing(void)
{
    TEST(generates(
        "10 PRINT 1,TAB(5);SPC(A);POS(0);FRE(\"\")\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    integer b_f_A = 0; (void)b_f_A;\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 PRINT 1,TAB(5);SPC(A);POS(0);FRE(\"\")\n"
        "    print_number(rt_out, 1.0);\n"
        "    print_comma(rt_out);\n"
        "    rt_tab(5.0, 10);\n"
        "    rt_spc((floating)b_f_A, 10);\n"
        "    print_number(rt_out, rt_pos(0.0));\n"
        "    print_number(rt_out, rt_fre(0.0));\n"
        "    print_newline(rt_out);\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// Arrays are rt_array, with the number of dimensions of their first use; DIM
// is rt_dim() and an element rt_elem(), whose pointer LET takes before the
// value is computed, which checks it: A(6) and B(I,4) are beyond the
// arrays. A simple variable in DIM does nothing. CLR frees them
static void test_arrays(void)
{
    TEST(generates(
        "10 DIM A(5),B(2,3),C\n"
        "20 A(6)=B(I,4)+C:CLR\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "static rt_array b_a_A = { \"A\", 1, rt_floats, NULL, 0, NULL };\n"
        "static rt_array b_a_B = { \"B\", 2, rt_floats, NULL, 0, NULL };\n"
        "\n"
        "\n"
        "static void b_clr(void)\n"
        "{\n"
        "    rt_clr_array(&b_a_A);\n"
        "    rt_clr_array(&b_a_B);\n"
        "    rt_clr();\n"
        "}\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    integer b_f_C = 0; (void)b_f_C;\n"
        "    integer b_f_I = 0; (void)b_f_I;\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 DIM A(5),B(2,3),C\n"
        "    rt_dim(&b_a_A, (const floating[]){5.0}, 10);\n"
        "    rt_dim(&b_a_B, (const floating[]){2.0, 3.0}, 10);\n"
        "    // 20 A(6)=B(I,4)+C:CLR\n"
        "    {\n"
        "        floating* b_element = rt_elemi1(&b_a_A, 6, 20);\n"
        "        *b_element = ((*rt_elemi2(&b_a_B, b_f_I, 4, 20)) + (floating)b_f_C);\n"
        "    }\n"
        "    b_clr();\n"
        "    b_f_C = 0.0;\n"
        "    b_f_I = 0.0;\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}

// An element that the analysis finds always within its array, which then
// exists, is found here, with no check: in the loop, A(I+3), B(I,3) and
// A(I). A(6) is beyond A, and keeps the check, which stops the program
static void test_arrays_within(void)
{
    TEST(generates(
        "10 DIM A(5),B(2,3)\n"
        "20 FOR I=0 TO 2:A(I+3)=B(I,3)+A(I):NEXT\n"
        "30 PRINT A(6)\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "static rt_array b_a_A = { \"A\", 1, rt_floats, NULL, 0, NULL };\n"
        "static rt_array b_a_B = { \"B\", 2, rt_floats, NULL, 0, NULL };\n"
        "\n"
        "static integer b_limit_0;\n"
        "static integer b_step_0;\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    integer b_f_I = 0; (void)b_f_I;\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 DIM A(5),B(2,3)\n"
        "    rt_dim(&b_a_A, (const floating[]){5.0}, 10);\n"
        "    rt_dim(&b_a_B, (const floating[]){2.0, 3.0}, 10);\n"
        "    // 20 FOR I=0 TO 2:A(I+3)=B(I,3)+A(I):NEXT\n"
        "    b_f_I = 0;\n"
        "    {\n"
        "        integer b_limit = 2;\n"
        "        integer b_step = 1;\n"
        "        b_limit_0 = b_limit;\n"
        "        b_step_0 = b_step;\n"
        "    }\n"
        "    // on to the next block\n"
        "\n"
        "b_B1:\n"
        "    // 20 FOR I=0 TO 2:A(I+3)=B(I,3)+A(I):NEXT\n"
        "    {\n"
        "        floating* b_element = ((floating*)b_a_A.data + (size_t)((b_f_I + 3)));\n"
        "        *b_element = ((*((floating*)b_a_B.data + ((size_t)(b_f_I) * b_a_B.sizes[1] + (size_t)(3)))) + (*((floating*)b_a_A.data + (size_t)(b_f_I))));\n"
        "    }\n"
        "    b_f_I += b_step_0;\n"
        "    if (b_f_I <= b_limit_0) goto b_B1;\n"
        "    // on to the next block\n"
        "\n"
        "    // 30 PRINT A(6)\n"
        "    print_number(rt_out, (*rt_elemi1(&b_a_A, 6, 30)));\n"
        "    print_newline(rt_out);\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}

// + - * in a LET with more than one check are computed without them, and
// checked once at the end: if the result is not finite, they overflowed,
// and are computed again with the checks, which stop the program. One
// check, as in D=A+B, is as it is
static void test_chain(void)
{
    TEST(generates(
        "10 INPUT A,B:C=A*B+A:D=A+B\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    floating b_f_A = 0.0; (void)b_f_A;\n"
        "    floating b_f_B = 0.0; (void)b_f_B;\n"
        "    floating b_f_C = 0.0; (void)b_f_C;\n"
        "    floating b_f_D = 0.0; (void)b_f_D;\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 INPUT A,B:C=A*B+A:D=A+B\n"
        "    while (rt_input(NULL)) {\n"
        "        floating b_n;\n"
        "        if (!rt_input_number(&b_n, 10)) {\n"
        "            continue;\n"
        "        }\n"
        "        b_f_A = b_n;\n"
        "        if (!rt_input_number(&b_n, 10)) {\n"
        "            continue;\n"
        "        }\n"
        "        b_f_B = b_n;\n"
        "        rt_input_end();\n"
        "    }\n"
        "    {\n"
        "        floating b_chain = ((b_f_A * b_f_B) + b_f_A);\n"
        "        if (!isfinite(b_chain)) {\n"
        "            b_chain = rt_add(rt_mul(b_f_A, b_f_B, 10), b_f_A, 10);\n"
        "        }\n"
        "        b_f_C = b_chain;\n"
        "    }\n"
        "    b_f_D = rt_add(b_f_A, b_f_B, 10);\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// Strings: literals are constants made at the start; a new string is
// computed into a temporary before the C statement that uses it, and
// released after it, unless LET hands it on to the variable; IF with
// temporaries computes its condition into b_true first; CLR empties them
static void test_strings(void)
{
    TEST(generates(
        "10 A$=\"AB\"+B$:B$=A$\n"
        "20 IF LEFT$(A$,1)=\"A\" THEN PRINT A$;LEN(A$+B$):CLR\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "static bstring b_s_A;\n"
        "static bstring b_s_B;\n"
        "static bstring b_c_1;\n"
        "static bstring b_c_2;\n"
        "\n"
        "\n"
        "static void b_clr(void)\n"
        "{\n"
        "    bstr_set(&b_s_A, NULL);\n"
        "    bstr_set(&b_s_B, NULL);\n"
        "    rt_clr();\n"
        "}\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    int b_true;\n"
        "    rt_init(argc, argv);\n"
        "    b_c_1 = bstr_constant(range_n(\"AB\", 2));\n"
        "    b_c_2 = bstr_constant(range_n(\"A\", 1));\n"
        "\n"
        "    // 10 A$=\"AB\"+B$:B$=A$\n"
        "    {\n"
        "        bstring b_t1 = bstr_concat(b_c_1, b_s_B);\n"
        "        bstr_set(&b_s_A, b_t1);\n"
        "    }\n"
        "    bstr_set(&b_s_B, bstr_retain(b_s_A));\n"
        "    // 20 IF LEFT$(A$,1)=\"A\" THEN PRINT A$;LEN(A$+B$):CLR\n"
        "    {\n"
        "        bstring b_t1 = rt_left(b_s_A, 1.0, 20);\n"
        "        b_true = bstr_compare(b_t1, b_c_2) == 0;\n"
        "        bstr_release(b_t1);\n"
        "    }\n"
        "    if (!(b_true)) goto b_end;\n"
        "\n"
        "    // 20 IF LEFT$(A$,1)=\"A\" THEN PRINT A$;LEN(A$+B$):CLR\n"
        "    oputb(rt_out, b_s_A);\n"
        "    {\n"
        "        bstring b_t1 = bstr_concat(b_s_A, b_s_B);\n"
        "        print_number(rt_out, (floating)bstr_len(b_t1));\n"
        "        bstr_release(b_t1);\n"
        "    }\n"
        "    print_newline(rt_out);\n"
        "    b_clr();\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// Integer variables and arrays hold 64 bits and are used as floating point
// numbers; a value assigned to them is rounded down by rt_integer(), also
// by FOR and NEXT, which allow them, unlike the C64
static void test_integers(void)
{
    TEST(generates(
        "10 A%=B%+1:C%(2)=A%\n"
        "20 FOR I%=1 TO A%:NEXT I%\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "static rt_array b_ai_C = { \"C%\", 1, rt_integers, NULL, 0, NULL };\n"
        "\n"
        "static integer b_limit_0;\n"
        "static integer b_step_0;\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    integer b_i_A = 0; (void)b_i_A;\n"
        "    integer b_i_B = 0; (void)b_i_B;\n"
        "    integer b_i_I = 0; (void)b_i_I;\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 A%=B%+1:C%(2)=A%\n"
        "    b_i_A = (b_i_B + 1);\n"
        "    {\n"
        "        integer* b_element = rt_ielemi1(&b_ai_C, 2, 10);\n"
        "        *b_element = b_i_A;\n"
        "    }\n"
        "    // 20 FOR I%=1 TO A%:NEXT I%\n"
        "    b_i_I = 1;\n"
        "    {\n"
        "        integer b_limit = b_i_A;\n"
        "        integer b_step = 1;\n"
        "        b_limit_0 = b_limit;\n"
        "        b_step_0 = b_step;\n"
        "    }\n"
        "    // on to the next block\n"
        "\n"
        "b_B1:\n"
        "    // 20 FOR I%=1 TO A%:NEXT I%\n"
        "    b_i_I += b_step_0;\n"
        "    if (b_i_I <= b_limit_0) goto b_B1;\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// DEF FN is a C function that sets its parameter for the call and puts it
// back; DEF sets which one FN calls. '<=>' computes both sides and is true
static void test_functions(void)
{
    TEST(generates(
        "10 DEF FN A(X)=X*X\n"
        "20 PRINT FN A(2);1<=>2\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "static int b_fd_A;\n"
        "static integer b_f_X;\n"
        "static floating b_fn_A(floating b_arg, line_number b_line);\n"
        "\n"
        "\n"
        "static floating b_fn_A_1(floating b_arg)\n"
        "{\n"
        "    // 10 DEF FN A(X)=X*X\n"
        "    integer b_saved = b_f_X;\n"
        "    floating b_result;\n"
        "    b_f_X = (integer)b_arg;\n"
        "    b_result = (floating)(b_f_X * b_f_X);\n"
        "    b_f_X = b_saved;\n"
        "    return b_result;\n"
        "}\n"
        "\n"
        "\n"
        "static floating b_fn_A(floating b_arg, line_number b_line)\n"
        "{\n"
        "    switch (b_fd_A) {\n"
        "        case 1: return b_fn_A_1(b_arg);\n"
        "    }\n"
        "    rt_undefined_fn(\"A\", b_line);\n"
        "    return 0.0;\n"
        "}\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 DEF FN A(X)=X*X\n"
        "    b_fd_A = 1;\n"
        "    // 20 PRINT FN A(2);1<=>2\n"
        "    print_number(rt_out, b_fn_A(2.0, 20));\n"
        "    print_number(rt_out, ((void)1.0, (void)2.0, -1.0));\n"
        "    print_newline(rt_out);\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// The items of DATA are a table given to rt_data() at the start, which READ
// takes from and RESTORE starts again; TI, TI$ and ST are the clock and the
// status of I/O, and setting TI$ sets the clock
// LIST writes the lines from the table b_listing, which is there only if
// there is LIST, and ends the program; so does NEW
// INPUT is a loop, which goes round again when a field cannot be read. Each
// value is read into b_n or b_s, which a variable or an element then gets
static void test_input(void)
{
    TEST(generates(
        "10 INPUT \"N\";A%,B$(I)\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "static rt_array b_as_B = { \"B$\", 1, rt_strings, NULL, 0, NULL };\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    integer b_i_A = 0; (void)b_i_A;\n"
        "    integer b_f_I = 0; (void)b_f_I;\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 INPUT \"N\";A%,B$(I)\n"
        "    while (rt_input(\"N\")) {\n"
        "        floating b_n;\n"
        "        bstring b_s;\n"
        "        if (!rt_input_number(&b_n, 10)) {\n"
        "            continue;\n"
        "        }\n"
        "        b_i_A = rt_integer(b_n, 10);\n"
        "        if (!rt_input_string(&b_s)) {\n"
        "            continue;\n"
        "        }\n"
        "        {\n"
        "            bstring* b_element = rt_selemi1(&b_as_B, b_f_I, 10);\n"
        "            bstr_set(b_element, b_s);\n"
        "        }\n"
        "        rt_input_end();\n"
        "    }\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// GET takes a key into each variable, as READ takes an item
static void test_get(void)
{
    TEST(generates(
        "10 GET A$,N%\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "static bstring b_s_A;\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    integer b_i_N = 0; (void)b_i_N;\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 GET A$,N%\n"
        "    bstr_set(&b_s_A, rt_get_string());\n"
        "    b_i_N = rt_integer(rt_get_number(10), 10);\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// OPEN, PRINT#, CMD, INPUT#, GET# and CLOSE call the support code; PRINT#
// writes to rt_out, and makes PRINT write to the screen again after it
static void test_files(void)
{
    TEST(generates(
        "10 OPEN 1,0:OPEN 4,4,7,\"P\":PRINT#4,\"A\";:CMD 4\n"
        "20 INPUT#1,A$,B:GET#1,C$:CLOSE 1\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "static bstring b_s_A;\n"
        "static bstring b_s_C;\n"
        "static bstring b_c_1;\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    floating b_f_B = 0.0; (void)b_f_B;\n"
        "    rt_init(argc, argv);\n"
        "    rt_disk(8, \".\", false);\n"
        "    b_c_1 = bstr_constant(range_n(\"P\", 1));\n"
        "\n"
        "    // 10 OPEN 1,0:OPEN 4,4,7,\"P\":PRINT#4,\"A\";:CMD 4\n"
        "    rt_open(1.0, 0.0, 0.0, NULL, 10);\n"
        "    rt_open(4.0, 4.0, 7.0, b_c_1, 10);\n"
        "    rt_print_to(4.0, 10);\n"
        "    oputz(rt_out, \"A\");\n"
        "    rt_print_done(10);\n"
        "    rt_cmd(4.0, 10);\n"
        "    // 20 INPUT#1,A$,B:GET#1,C$:CLOSE 1\n"
        "    rt_input_file(1.0, 20);\n"
        "    bstr_set(&b_s_A, rt_input_file_string(20));\n"
        "    b_f_B = rt_input_file_number(20);\n"
        "    rt_get_file(1.0, 20);\n"
        "    bstr_set(&b_s_C, rt_get_file_string());\n"
        "    rt_close(1.0, 20);\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


static void test_list_new(void)
{
    TEST(generates(
        "10 ?\"A\":IF A THEN LIST\n"
        "20 LIST -10:new\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "\n"
        "\n"
        "static const rt_listed b_listing[] = {\n"
        "    { 10, \"PRINT\\\"A\\\":IF A THEN LIST\" },\n"
        "    { 20, \"LIST -10:NEW\" },\n"
        "};\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    integer b_f_A = 0; (void)b_f_A;\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 ?\"A\":IF A THEN LIST\n"
        "    oputz(rt_out, \"A\");\n"
        "    print_newline(rt_out);\n"
        "    if (!(b_f_A != 0)) goto b_B2;\n"
        "\n"
        "    // 10 ?\"A\":IF A THEN LIST\n"
        "    rt_list(b_listing, 2, 0, NO_LINE_NUMBER);\n"
        "    goto b_end;\n"
        "\n"
        "b_B2:\n"
        "    // 20 LIST -10:new\n"
        "    rt_list(b_listing, 2, 0, 10);\n"
        "    goto b_end;\n"
        "\n"
        "    // 20 LIST -10:new\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


static void test_data_clock(void)
{
    TEST(generates(
        "10 DATA 1,\"A\"\n"
        "20 READ A,B$:RESTORE:TI$=\"000000\":PRINT TI;TI$;ST\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "static bstring b_s_B;\n"
        "static bstring b_c_1;\n"
        "\n"
        "\n"
        "static const rt_data_item b_data[] = {\n"
        "    { \"1\", 1, true, 1.0, 10 },\n"
        "    { \"A\", 1, false, 0.0, 10 },\n"
        "};\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    integer b_f_A = 0; (void)b_f_A;\n"
        "    rt_init(argc, argv);\n"
        "    rt_data(b_data, 2);\n"
        "    b_c_1 = bstr_constant(range_n(\"000000\", 6));\n"
        "\n"
        "    // 10 DATA 1,\"A\"\n"
        "    // 20 READ A,B$:RESTORE:TI$=\"000000\":PRINT TI;TI$;ST\n"
        "    b_f_A = (integer)rt_read_number(20);\n"
        "    bstr_set(&b_s_B, rt_read_string(20));\n"
        "    rt_restore();\n"
        "    rt_set_clock(b_c_1, 20);\n"
        "    print_number(rt_out, (floating)clock_jiffies());\n"
        "    {\n"
        "        bstring b_t1 = clock_hms();\n"
        "        oputb(rt_out, b_t1);\n"
        "        bstr_release(b_t1);\n"
        "    }\n"
        "    print_number(rt_out, rt_st());\n"
        "    print_newline(rt_out);\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// GOSUB last in the program jumps to the subroutine, which returns to the
// end
static void test_gosub_last(void)
{
    TEST(generates(
        "10 GOTO 30\n20 PRINT \"SUB\":RETURN\n30 GOSUB 20\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 GOTO 30\n"
        "    goto b_B2;\n"
        "\n"
        "b_B1:\n"
        "    // 20 PRINT \"SUB\":RETURN\n"
        "    oputz(rt_out, \"SUB\");\n"
        "    print_newline(rt_out);\n"
        "    goto b_end;\n"
        "\n"
        "b_B2:\n"
        "    // 30 GOSUB 20\n"
        "    goto b_B1;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// SAVE and VERIFY get the program, as listed and as the C64 saves it; a
// name left out is NULL, and a device left out 1, the tape
static void test_save(void)
{
    TEST(generates(
        "10 SAVE \"X\",8:VERIFY\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "static bstring b_c_1;\n"
        "\n"
        "\n"
        "static const rt_listed b_listing[] = {\n"
        "    { 10, \"SAVE \\\"X\\\",8:VERIFY\" },\n"
        "};\n"
        "\n"
        "\n"
        "static const rt_program b_program = { b_listing, 1, \"\\001\\010\\017\\010\\012\\000\\224 \\\"X\\\",8:\\225\\000\\000\\000\", 18, 0 };\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    rt_init(argc, argv);\n"
        "    rt_disk(8, \".\", false);\n"
        "    b_c_1 = bstr_constant(range_n(\"X\", 1));\n"
        "\n"
        "    // 10 SAVE \"X\",8:VERIFY\n"
        "    rt_save(&b_program, b_c_1, 8.0, 0.0, 10);\n"
        "    rt_verify(&b_program, NULL, 1.0, 0.0, 10);\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// --args: NAME% and NAME$() get the arguments at the start and after CLR;
// the array cannot be in DIM, and has one index
static void test_args(void)
{
    codegen_options options = { NULL, 0, NULL, NULL, false, "ARGS", true, NULL, 0, NULL, NULL, NULL, 0, { NULL, NULL, NULL } };
    TEST(generates_with(
        "10 PRINT AR%;AR$(1)\n20 CLR\n", &options,

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "static integer b_i_AR;\n"
        "static rt_array b_as_AR = { \"AR$\", 1, rt_strings, NULL, 0, NULL };\n"
        "\n"
        "\n"
        "static void b_args(void)\n"
        "{\n"
        "    b_i_AR = rt_arg_count();\n"
        "    rt_args(&b_as_AR);\n"
        "}\n"
        "\n"
        "\n"
        "static void b_clr(void)\n"
        "{\n"
        "    b_i_AR = 0;\n"
        "    rt_clr_array(&b_as_AR);\n"
        "    rt_clr();\n"
        "    b_args();\n"
        "}\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    rt_init(argc, argv);\n"
        "    b_args();\n"
        "\n"
        "    // 10 PRINT AR%;AR$(1)\n"
        "    print_number(rt_out, (floating)b_i_AR);\n"
        "    oputb(rt_out, (*rt_selemi1(&b_as_AR, 1, 10)));\n"
        "    print_newline(rt_out);\n"
        "    // 20 CLR\n"
        "    b_clr();\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
    TEST(fails_with("10 DIM AR$(5)\n", &options,
                    "10 DIM AR$(5)\n"
                    "       ^\n"
                    "prog.bas:10: error: AR$() gets the arguments of the program by --args, so "
                    "it cannot be in DIM\n"));
    TEST(fails_with("10 PRINT AR$(1,2)\n", &options,
                    "10 PRINT AR$(1,2)\n"
                    "         ^\n"
                    "prog.bas:10: error: AR$() gets the arguments of the program by --args, so "
                    "it has 1 index, not 2\n"));
    // By default, without --args given, the program keeps its own AR$(),
    // with a warning
    codegen_options by_default = { NULL, 0, NULL, NULL, false, "AR", false, NULL, 0, NULL, NULL, NULL, 0, { NULL, NULL, NULL } };
    build("10 DIM AR$(5):PRINT AR%\n");
    cbuf_clear(&code);
    cbuf_clear(&written);
    generate_c(&code, ast.current, &by_default);
    TEST(!strstr(cbuf_getz(&code), "b_args"));
    TEST(equals_zz(cbuf_getz(&written),
                   "10 DIM AR$(5):PRINT AR%\n"
                   "       ^\n"
                   "prog.bas:10: warning: AR$() is in DIM, so it is the program's own, and the "
                   "arguments of the program are not given to it; --args=NAME gives them other "
                   "names, and --no-args none\n"));
}


// POKE, PEEK and WAIT call the support code; WAIT without its third value
// XORs with 0
static void test_memory(void)
{
    TEST(generates(
        "10 POKE 53281,PEEK(1):WAIT 198,255:WAIT 1,8,8\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 POKE 53281,PEEK(1):WAIT 198,255:WAIT 1,8,8\n"
        "    rt_poke(53281.0, rt_peek(1.0, 10), 10);\n"
        "    rt_wait(198.0, 255.0, 0.0, 10);\n"
        "    rt_wait(1.0, 8.0, 8.0, 10);\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// SYS calls the machine code; BRK in it ends the program
static void test_sys(void)
{
    TEST(generates("10 SYS 49152:PRINT 1\n",
        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    rt_init(argc, argv);\n"
        "    rt_disk(8, \".\", false);\n"
        "\n"
        "    // 10 SYS 49152:PRINT 1\n"
        "    if (!rt_sys(49152.0, 10)) goto b_end;\n"
        "    print_number(rt_out, 1.0);\n"
        "    print_newline(rt_out);\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


// What cannot be compiled is an error at its place, and nothing is written
static void test_errors(void)
{
    // e_test is never supported, so this stays true whatever is added
    parser.parse.test_syntax = true;
    TEST(fails("10 PRINT 1+!\n",
               "10 PRINT 1+!\n"
               "           ^\n"
               "prog.bas:10: error: test is not supported by the compiler yet\n"));
    parser.parse.test_syntax = false;
    TEST(fails("10 GOTO 20\n",
               "10 GOTO 20\n"
               "        ^\n"
               "prog.bas:10: error: Line 20 does not exist\n"));
    TEST(fails("10 PRINT A(1)\n20 CLR:PRINT A(1,1)\n",
               "20 CLR:PRINT A(1,1)\n"
               "             ^\n"
               "prog.bas:20: error: A() with 2 indices here, but 1 in line 10, is not "
               "supported by the compiler yet\n"));
    TEST(fails("10 ON X GOSUB 10,20\n",
               "10 ON X GOSUB 10,20\n"
               "                 ^\n"
               "prog.bas:10: error: Line 20 does not exist\n"));
}


// Tests of codegen.c
// A$=A$+... appends to A$, in place where it can, unless what is added
// uses A$
static void test_append(void)
{
    TEST(generates(
        "10 A$=A$+B$+MID$(B$,2):C$=C$+C$\n",

        "\n"
        "\n"
        "// The program prog.bas\n"
        "\n"
        "static bstring b_s_A;\n"
        "static bstring b_s_B;\n"
        "static bstring b_s_C;\n"
        "\n"
        "\n"
        "int main(int argc, char* argv[])\n"
        "{\n"
        "    rt_init(argc, argv);\n"
        "\n"
        "    // 10 A$=A$+B$+MID$(B$,2):C$=C$+C$\n"
        "    {\n"
        "        bstring b_t1 = rt_mid(b_s_B, 2.0, 0.0, 1, 10);\n"
        "        bstr_append(&b_s_A, b_s_B);\n"
        "        bstr_append(&b_s_A, b_t1);\n"
        "        bstr_release(b_t1);\n"
        "    }\n"
        "    {\n"
        "        bstring b_t1 = bstr_concat(b_s_C, b_s_C);\n"
        "        bstr_set(&b_s_C, b_t1);\n"
        "    }\n"
        "    goto b_end;\n"
        "\n"
        "b_end:\n"
        "    return rt_end();\n"
        "}\n"));
}


void test_codegen(void)
{
    cbuf_init(&written, 0);
    cbuf_init(&code, 0);
    msg_capture(&written);
    test_milestone();
    test_statements();
    test_small();
    test_line_directives();
    test_on_stop();
    test_run_clr_cont();
    test_logic();
    test_math();
    test_print_spacing();
    test_arrays();
    test_arrays_within();
    test_chain();
    test_strings();
    test_append();
    test_integers();
    test_functions();
    test_data_clock();
    test_list_new();
    test_input();
    test_get();
    test_files();
    test_memory();
    test_gosub_last();
    test_args();
    test_save();
    cbuf_clear(&written);
    test_sys();
    test_errors();
    if (ast.current) {
        ast_free_prog(ast.current);
        ast.current = NULL;
    }
    msg_release();
    cbuf_free(&code);
    cbuf_free(&written);
}
