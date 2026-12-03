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
#include <string.h>
#include "test_analysis.h"


// Messages are written here during the tests
static char_buffer written;


// Dumps are written here
static char_buffer dumped;


// Parse 'source' as the program ast.current, freeing any before it, and run
// resolve_variables() on it with 'warn'. What it writes is in 'written'
static void resolve(const char* source, bool warn)
{
    if (ast.current) {
        ast_free_prog(ast.current);
    }
    ast.current = ast_new_prog(ustr_get_z("PROG"), ustr_get_z("prog.bas"));
    parse_lines(source, NULL);
    resolve_lines(ast.current);
    collect_data(ast.current);
    cbuf_clear(&written);
    resolve_variables(ast.current, warn);
    build_cfg(ast.current);
    analysis_check_prog(ast.current);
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


// Whether the symbols of ast.current are dumped as 'expect'
static bool symbols_are(const char* expect)
{
    cbuf_clear(&dumped);
    ast_dump_prog(&dumped, ast.current, true);
    const char* symbols = strstr(cbuf_getz(&dumped), "SYMBOLS");
    if (!symbols || !equals_zz(symbols, expect)) {
        fprintf(stderr, "expected: %sgot:      %s", expect, symbols ? symbols : "nothing\n");
        return false;
    }
    return true;
}


// Variables and functions: one symbol for each name and type, where only the
// first two characters of a name count, as on the C64. An array used with
// another number of indices, and FN without DEF FN, give warnings
static void test_resolve_variables(void)
{
    const char* source =
        "10 DIM A(10),B$(2,3):A=1:AB%=2:ABC$=\"X\"\n"
        "20 A(1)=FN F(A)+LEN(B$(1,2))\n"
        "30 DEF FN F(X)=X*2:PRINT AB$,ABX%\n"
        "40 PRINT A(1,2);FN G(1)\n";
    const char* warnings =
        "40 PRINT A(1,2);FN G(1)\n"
        "         ^\n"
        "prog.bas:40: warning: A() has 2 indices here, but 1 in line 10\n"
        "40 PRINT A(1,2);FN G(1)\n"
        "                ^\n"
        "prog.bas:40: warning: FN G is not defined by DEF FN anywhere\n";
    const char* symbols =
        "SYMBOLS A( used 3 with 1 index, B$( used 2 with 2 indices, A used 2, "
        "AB% used 2, AB$ used 2, FN F used 2 defined 1, X used 2, FN G used 1 defined 0\n";
    resolve(source, true);
    TEST(wrote(warnings));
    TEST(symbols_are(symbols));

    // The variables of line 20
    const ast_stmt* let = ast.current->lines.items[1]->stmts.first;
    const ast_expr* element = let->param.items[0];
    const ast_expr* fn = let->param.items[1]->arguments.items[0];
    TEST(element->analysis.symbol == ast.current->analysis.symbols.first);
    TEST(equals_rz(fn->analysis.symbol->key->text, "FN F"));
    TEST(fn->analysis.symbol->index == 5);
    TEST(fn->arguments.items[0]->analysis.symbol->index == 2);

    // A second run gives the same, also the warnings
    cbuf_clear(&written);
    resolve_variables(ast.current, true);
    analysis_check_prog(ast.current);
    TEST(wrote(warnings));
    TEST(symbols_are(symbols));

    // Without warnings, nothing is written
    cbuf_clear(&written);
    resolve_variables(ast.current, false);
    analysis_check_prog(ast.current);
    TEST(wrote(""));
    TEST(symbols_are(symbols));
}


// A program without lines, or without variables, has no symbols
static void test_no_symbols(void)
{
    resolve("", true);
    TEST(wrote(""));
    TEST(symbols_are("SYMBOLS\n"));
    TEST(ast.current->analysis.symbols.count == 0);

    resolve("10 PRINT 1+2:GOTO 10\n", true);
    TEST(wrote(""));
    TEST(symbols_are("SYMBOLS\n"));
}


// A simple variable and an array of the same name and type are two symbols,
// for each of the three types
static void test_scalar_and_array(void)
{
    resolve("10 A=1:A(1)=2:A%=3:A%(1)=4:A$=\"\":A$(1)=A$\n", true);
    TEST(wrote(""));
    TEST(symbols_are("SYMBOLS A used 1, A( used 1 with 1 index, A% used 1, "
                     "A%( used 1 with 1 index, A$ used 2, A$( used 1 with 1 index\n"));
}


// The parameter of DEF FN is the variable of the same name: on the C64 it is
// saved while the function runs, and restored after
static void test_fn_parameter(void)
{
    resolve("10 X=1:DEF FN F(X)=X+1:PRINT FN F(X),X\n", true);
    TEST(wrote(""));
    TEST(symbols_are("SYMBOLS X used 5, FN F used 2 defined 1\n"));
}


// An array in DIM after it is dimensioned or used gets a warning, in the
// order of the text, and the first DIM is remembered
static void test_dim(void)
{
    resolve("10 A(1)=1\n"
            "20 DIM A(2,3)\n"
            "30 DIM A(5)\n"
            "40 DIM B(1),B(2)\n"
            "50 DIM C:DIM C\n"
            "60 DIM D(1):D(1,2)=0\n"
            "70 DIM E%(1):IF E%(1) THEN DIM E%(2)\n", true);
    TEST(wrote("20 DIM A(2,3)\n"
               "       ^\n"
               "prog.bas:20: warning: A() is dimensioned after its use in line 10\n"
               "30 DIM A(5)\n"
               "       ^\n"
               "prog.bas:30: warning: A() is dimensioned again, first in line 20\n"
               "40 DIM B(1),B(2)\n"
               "            ^\n"
               "prog.bas:40: warning: B() is dimensioned again, first in line 40\n"
               "60 DIM D(1):D(1,2)=0\n"
               "            ^\n"
               "prog.bas:60: warning: D() has 2 indices here, but 1 in line 60\n"
               "70 DIM E%(1):IF E%(1) THEN DIM E%(2)\n"
               "                               ^\n"
               "prog.bas:70: warning: E%() is dimensioned again, first in line 70\n"));
    const ast_symbol_table* symbols = &ast.current->analysis.symbols;
    const ast_symbol* a = symbols->first;
    TEST(a->dim && a->dim->line->lineno == 20 && a->first_use->line->lineno == 10);
    const ast_symbol* b = a->next;
    TEST(b->dim == b->first_use);
    const ast_symbol* c = b->next;
    TEST(c->type == v_float && !c->dim);
}


// Tests of symbols.c
void test_symbols(void)
{
    cbuf_init(&written, 0);
    cbuf_init(&dumped, 0);
    msg_capture(&written);
    test_resolve_variables();
    test_no_symbols();
    test_scalar_and_array();
    test_fn_parameter();
    test_dim();
    ast_free_prog(ast.current);
    ast.current = NULL;
    msg_release();
    cbuf_free(&dumped);
    cbuf_free(&written);
}
