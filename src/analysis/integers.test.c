#include <analysis/integers.h>
#include <analysis/symbols.h>
#include <ast.h>
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <testing.h>
#include <stdbool.h>
#include <stdio.h>
#include "test_analysis.h"


// The programs being tested, a complex of up to two
static ast_prog* progs[2];
static size_t prog_count;


// Free the programs
static void free_progs(void)
{
    for (size_t i = 0; i < prog_count; ++i) {
        ast_free_prog(progs[i]);
    }
    prog_count = 0;
    ast.current = NULL;
}


// Parse 'source' as one more program of the complex, and analyse it as far
// as analyse_integers() needs
static void add_prog(const char* source)
{
    ast.current = ast_new_prog(ustr_get_z("PROG"), ustr_get_z("prog.bas"));
    parse_lines(source, NULL);
    resolve_lines(ast.current);
    collect_data(ast.current);
    resolve_variables(ast.current, false);
    progs[prog_count++] = ast.current;
    ast.current = NULL;
}


// Analyse the program 'source' alone
static void analyse(const char* source)
{
    free_progs();
    add_prog(source);
    analyse_integers(progs, prog_count);
}


// Whether what is known of 'known' is whole numbers from 'lo' to 'hi', where
// INTEGER_MIN and INTEGER_MAX are no bound
static bool is_range(const ast_known_int* known, integer lo, integer hi)
{
    if (!known->good || known->min_value != lo || known->max_value != hi
            || known->got_value != (lo == hi) || (known->got_value && known->value != lo)) {
        fprintf(stderr, "got good=%d [%lld..%lld], expected [%lld..%lld]\n", known->good,
                (long long)known->min_value, (long long)known->max_value, (long long)lo,
                (long long)hi);
        return false;
    }
    return true;
}


// The symbol of 'key' in program 'k'
static const ast_symbol* symbol_of(size_t k, const char* key)
{
    return (const ast_symbol*)symtab_find(&progs[k]->analysis.symbols.table, ustr_get_z(key));
}


// Whether the variable of 'key' in the first program holds whole numbers
// from 'lo' to 'hi'
static bool holds(const char* key, integer lo, integer hi)
{
    const ast_symbol* symbol = symbol_of(0, key);
    return symbol && is_range(&symbol->known, lo, hi);
}


// Whether the variable of 'key' in the first program may hold other than
// whole numbers
static bool not_whole(const char* key)
{
    const ast_symbol* symbol = symbol_of(0, key);
    return symbol && !symbol->known.good;
}


// A variable is 0 before it is set; FOR gives bounds; a bound that keeps
// moving is widened to none
static void test_variables(void)
{
    analyse("10 PRINT A\n");
    TEST(holds("A", 0, 0));
    analyse("10 FOR I=1 TO 10:NEXT\n");
    TEST(holds("I", 0, 11));
    analyse("10 FOR I=10 TO 1 STEP -3:NEXT\n");
    TEST(holds("I", -2, 10));
    analyse("10 FOR I=1 TO 10 STEP 0.5:NEXT\n");
    TEST(not_whole("I"));
    analyse("10 B=B+1:GOTO 10\n");
    TEST(holds("B", 0, INTEGER_MAX));
    analyse("10 B=B-2:C=C*2:GOTO 10\n");
    TEST(holds("B", INTEGER_MIN, 0));
    TEST(holds("C", 0, 0));
    // Beyond 2^53 a whole number is no bound
    analyse("10 A=18014398509481984\n");
    TEST(holds("A", 0, INTEGER_MAX));
}


// What operators and functions give
static void test_expressions(void)
{
    analyse("10 A=7/2:B=2^2:C=RND(1):D=SQR(4)\n");
    TEST(not_whole("A"));
    TEST(not_whole("B"));
    TEST(not_whole("C"));
    TEST(not_whole("D"));
    analyse("10 A=(X=Y):B=(X<1)AND(Y>2):C=NOT 0:D=PEEK(1)-1:E=INT(RND(1)*6)+1\n");
    TEST(holds("A", -1, 0));
    TEST(holds("B", -1, 0));
    TEST(holds("C", -1, 0));      // 0 before it is set
    TEST(holds("D", -1, 254));
    TEST(holds("E", INTEGER_MIN, INTEGER_MAX));
    analyse("10 A=ABS(-5):B=SGN(X):C=LEN(\"AB\"):D=ASC(\"A\"):E=255 AND 7:F=4 OR 3\n");
    TEST(holds("A", 0, 5));
    TEST(holds("B", -1, 1));
    TEST(holds("C", 0, INTEGER_MAX));
    TEST(holds("D", 0, 0x10FFFF));
    TEST(holds("E", 0, 7));
    TEST(holds("F", 0, 7));
    // What is known of an expression is written on it
    analyse("10 FOR I=1 TO 10:A=I*2+1:NEXT\n");
    const ast_expr* value = progs[0]->lines.items[0]->stmts.first->next->param.items[1];
    TEST(is_range(&value->known.number.int_val, 1, 23));
}


// INPUT, READ, GET and FN
static void test_statements(void)
{
    analyse("10 INPUT A,B%\n");
    TEST(not_whole("A"));
    TEST(holds("B%", INTEGER_MIN, INTEGER_MAX));
    analyse("10 READ A,B$:DATA 3,X,-2,7\n");
    TEST(holds("A", -2, 7));
    analyse("10 READ A:DATA 1,2.5\n");
    TEST(not_whole("A"));
    analyse("10 GET A:GET#1,B\n");
    TEST(holds("A", 0, 9));
    TEST(holds("B", 0, 9));
    // The parameter of FN is its variable, set by each call
    analyse("10 DEF FN Q(X)=X*X:A=FN Q(3):B=FN Q(-1)\n");
    TEST(holds("X", -1, 3));
    TEST(holds("A", -3, 9));
}


// The programs of a complex share their variables
static void test_complex(void)
{
    free_progs();
    add_prog("10 A=5:LOAD \"TWO\"\n");
    add_prog("10 B=A*2:A=A/2\n");
    analyse_integers(progs, prog_count);
    TEST(not_whole("A"));
    TEST(symbol_of(1, "B") && !symbol_of(1, "B")->known.good);
    free_progs();
    add_prog("10 A=5:LOAD \"TWO\"\n");
    add_prog("10 B=A*2\n");
    analyse_integers(progs, prog_count);
    TEST(holds("A", 0, 5));
    TEST(symbol_of(1, "B") && is_range(&symbol_of(1, "B")->known, 0, 10));
}


// Tests of integers.c
void test_integers(void)
{
    test_variables();
    test_expressions();
    test_statements();
    test_complex();
    free_progs();
}
