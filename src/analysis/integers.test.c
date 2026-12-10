#include <analysis/cfg.h>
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
    build_cfg(ast.current);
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
    TEST(holds("E", 0, 7));       // RND is from 0 to 1
    analyse("10 A=ABS(-5):B=SGN(X):C=LEN(\"AB\"):D=ASC(\"A\"):E=255 AND 7:F=4 OR 3\n");
    TEST(holds("A", 0, 5));
    TEST(holds("B", -1, 1));
    TEST(holds("C", 0, (integer)BSTR_MAX_POINTS));    // At most 2^48 characters
    TEST(holds("D", 0, 0x10FFFF));
    TEST(holds("E", 0, 7));
    TEST(holds("F", 0, 7));
    // What is known of an expression is written on it
    analyse("10 FOR I=1 TO 10:A=I*2+1:NEXT\n");
    const ast_expr* value = progs[0]->lines.items[0]->stmts.first->next->param.items[1];
    TEST(is_range(&value->known.number.int_val, 3, 21));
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
    TEST(holds("A", 0, 9));
}


// The programs of a complex share their variables
static void test_complex(void)
{
    free_progs();
    add_prog("10 A=5:LOAD \"TWO\"\n");
    add_prog("10 B=A*2:A=A/2\n");
    analyse_integers(progs, prog_count);
    TEST(not_whole("A"));
    // B is set before A is divided, where A is 5
    TEST(symbol_of(1, "B") && is_range(&symbol_of(1, "B")->known, 0, 10));
    free_progs();
    add_prog("10 A=5:LOAD \"TWO\"\n");
    add_prog("10 B=A*2\n");
    analyse_integers(progs, prog_count);
    TEST(holds("A", 0, 5));
    TEST(symbol_of(1, "B") && is_range(&symbol_of(1, "B")->known, 0, 10));
    // An array is kept by LOAD, with its bounds, but not if the programs
    // use it with other numbers of indices
    free_progs();
    add_prog("10 DIM A(20):LOAD \"TWO\"\n");
    add_prog("10 A(15)=1\n");
    analyse_integers(progs, prog_count);
    TEST(progs[1]->lines.items[0]->stmts.first->param.items[0]->analysis.in_bounds);
    free_progs();
    add_prog("10 DIM A(20):LOAD \"TWO\"\n");
    add_prog("10 CLR:DIM A(20,20):A(15,15)=1\n");
    analyse_integers(progs, prog_count);
    TEST(!progs[1]->lines.items[0]->stmts.first->next->next->param.items[0]->analysis.in_bounds);
}


// Each place in the program has its own ranges: conditions narrow them,
// and the loops of GOTO get bounds
static void test_flow(void)
{
    analyse("10 K=0\n20 K=K+1\n30 IF K<1000 THEN 20\n");
    TEST(holds("K", 0, 1000));
    const ast_expr* sum = progs[0]->lines.items[1]->stmts.first->param.items[1];
    TEST(is_range(&sum->known.number.int_val, 1, 1000));
    analyse("10 K=K+1:IF K>=100 THEN END\n20 GOTO 10\n");
    TEST(holds("K", 0, 100));
    analyse("10 IF A=0 THEN B=A+1\n");
    TEST(holds("B", 0, 1));
    analyse("10 INPUT A:IF A<5 AND A>-5 THEN B=A\n");
    TEST(not_whole("B"));       // A may be a fraction
    analyse("10 READ A:IF A>2 AND A<10 THEN B=A\n20 DATA 1,5,20\n");
    TEST(holds("B", 0, 9));
    // X+C, X-C, C*X and X+X narrow X
    analyse("10 READ A:IF A+A>20 THEN END\n20 B=A:IF A-3<0 THEN C=A\n30 IF 4*A>=8 THEN D=A\n"
            "40 IF A+5<=7 THEN E=A\n50 DATA 1,30\n");
    TEST(holds("B", 0, 10));
    TEST(holds("C", 0, 2));
    TEST(holds("D", 0, 10));        // 0 before it is set
    TEST(holds("E", 0, 2));
    analyse("10 FOR I=1 TO 10:FOR J=1 TO I:NEXT J,I\n");
    TEST(holds("I", 0, 11));
    TEST(holds("J", 0, 11));
    // NEXT adds the step to what the variable holds
    analyse("10 FOR I=1 TO 10:I=1000:NEXT\n");
    TEST(holds("I", 0, 1001));
    // A subroutine returns to after each GOSUB, with what it set
    analyse("10 GOSUB 100:B=A:GOSUB 200:C=A:END\n100 A=1:RETURN\n200 A=A*1000:RETURN\n");
    TEST(holds("B", 0, 1));
    TEST(holds("C", 0, 1000));
    // RUN and CLR clear the variables
    analyse("10 A=A+1:IF A<5 THEN RUN\n");
    TEST(holds("A", 0, 1));
    analyse("10 A=7.5:CLR:B=A\n");
    TEST(holds("B", 0, 0));
    // Where the program never comes, nothing is known
    analyse("10 END\n20 A=1+2\n");
    TEST(holds("A", 0, 0));
    const ast_expr* never = progs[0]->lines.items[1]->stmts.first->param.items[1];
    TEST(!never->known.number.int_val.good);
}


// INT(A/B) of whole numbers is whole with bounds, and the checks of a
// statement tell what holds after it
static void test_division(void)
{
    analyse("10 FOR I=-7 TO 7:A=INT(I/2):B=INT(I/-3):NEXT\n");
    TEST(holds("A", -4, 3));
    TEST(holds("B", -3, 2));        // INT(7/-3) is -3
    analyse("10 READ D:C=INT(5/D):DATA -1,1\n");
    TEST(holds("C", INTEGER_MIN, INTEGER_MAX));     // D may be -1 or 1
    analyse("10 READ D:A=1/D:B=D:DATA 0,1,5\n");
    TEST(holds("B", 0, 5));         // 0 before it is set
    const ast_stmt* copy = progs[0]->lines.items[0]->stmts.first->next->next;
    TEST(is_range(&copy->param.items[1]->known.number.int_val, 1, 5));
    analyse("10 A=7/B:C=1\n");
    TEST(holds("C", 0, 0));         // Never set: the division always stops
    analyse("10 READ X:A=SQR(X):B=X:DATA -2,4\n");
    copy = progs[0]->lines.items[0]->stmts.first->next->next;
    TEST(is_range(&copy->param.items[1]->known.number.int_val, 0, 4));
}


// The element of 'n'th statement of line 'line', counted from 0, as its
// first parameter
static const ast_expr* element_of(size_t line, size_t n)
{
    const ast_stmt* stmt = progs[0]->lines.items[line]->stmts.first;
    for (size_t i = 0; i < n; ++i) {
        stmt = stmt->next;
    }
    return stmt->param.items[0];
}


// An element is within its array where the array surely exists and each
// index is from 0 to its bound: after DIM, with its bounds, or after a use,
// with 10; CLR and RUN take away an array
static void test_bounds(void)
{
    analyse("10 DIM A(20):FOR I=0 TO 20:A(I)=1:NEXT\n");
    TEST(element_of(0, 2)->analysis.in_bounds);
    analyse("10 DIM A(20):FOR I=0 TO 21:A(I)=1:NEXT\n");
    TEST(!element_of(0, 2)->analysis.in_bounds);     // 21 is beyond
    analyse("10 DIM A(20):FOR I=-1 TO 20:A(I)=1:NEXT\n");
    TEST(!element_of(0, 2)->analysis.in_bounds);     // -1 is below
    // The first use makes the array, with 10, so a later one is within it
    analyse("10 A(1)=1:A(10)=2:A(11)=3\n");
    TEST(!element_of(0, 0)->analysis.in_bounds);
    TEST(element_of(0, 1)->analysis.in_bounds);
    TEST(!element_of(0, 2)->analysis.in_bounds);
    // CLR takes it away
    analyse("10 DIM A(20):A(5)=1:CLR:A(5)=2\n");
    TEST(element_of(0, 1)->analysis.in_bounds);
    TEST(!element_of(0, 3)->analysis.in_bounds);
    // Two DIM give the smaller bounds
    analyse("10 READ X:IF X THEN DIM A(5,30):GOTO 30\n20 DIM A(9,20)\n30 A(5,20)=1:A(6,20)=2\n"
            "40 DATA 0,1\n");
    TEST(progs[0]->lines.items[2]->stmts.first->param.items[0]->analysis.in_bounds);
    TEST(!progs[0]->lines.items[2]->stmts.first->next->param.items[0]->analysis.in_bounds);
}

// The value of the LET that is the 'n'th statement of line 'line' of
// program 'k', counted from 0
static const ast_known_int* value_of(size_t k, size_t line, size_t n)
{
    const ast_stmt* stmt = progs[k]->lines.items[line]->stmts.first;
    for (size_t i = 0; i < n; ++i) {
        stmt = stmt->next;
    }
    return &stmt->param.items[1]->known.number.int_val;
}


// The difference of two variables that are compared or subtracted is known:
// IF narrows it, and each way of setting either of them changes it
static void test_pairs(void)
{
    const char* data = "90 DATA 1,9,5,2,8\n";
    char source[200];
    // J>G is J-G from 1, and then J=J-G is from 1
    snprintf(source, sizeof source, "10 READ J,G:IF J<=G THEN END\n20 D=J-G:J=J-G:E=J\n%s", data);
    analyse(source);
    TEST(is_range(value_of(0, 1, 0), 1, 8));
    TEST(is_range(value_of(0, 1, 2), 1, 8));
    // With constants on both sides; and with an integer variable
    snprintf(source, sizeof source, "10 READ J%%,G:IF J%%+1>G-2 THEN END\n20 D=J%%-G\n%s", data);
    analyse(source);
    TEST(is_range(value_of(0, 1, 0), -8, -3));
    // G=G+5 moves the difference by 5
    snprintf(source, sizeof source, "10 READ J,G:IF J<=G THEN END\n20 G=G+5:D=J-G\n%s", data);
    analyse(source);
    TEST(is_range(value_of(0, 1, 1), -4, 3));
    // READ, INPUT, GET and CLR set G without the difference
    snprintf(source, sizeof source, "10 READ J,G:IF J<=G THEN END\n20 READ G:D=J-G\n%s", data);
    analyse(source);
    TEST(is_range(value_of(0, 1, 1), -7, 8));
    analyse("10 READ J,G:IF J<=G THEN END\n20 GET G:D=J-G\n90 DATA 1,9,5,2,8\n");
    TEST(is_range(value_of(0, 1, 1), -7, 9));
    analyse("10 READ J,G:IF J<=G THEN END\n20 INPUT G:D=J-G\n90 DATA 1,9,5,2,8\n");
    TEST(!value_of(0, 1, 1)->good);
    analyse("10 READ J,G:IF J<=G THEN END\n20 CLR:D=J-G\n90 DATA 1,9,5,2,8\n");
    TEST(is_range(value_of(0, 1, 1), 0, 0));
    // FOR sets it, and NEXT adds the step
    analyse("10 FOR I=1 TO 10:FOR J=I TO 10:D=J-I:NEXT J,I\n");
    TEST(is_range(value_of(0, 0, 2), 0, 9));
    // Not of a parameter of DEF FN, which FN sets
    analyse("10 DEF FN F(X)=X-G:READ G:X=G+1:D=FN F(G)\n20 DATA 1,5\n");
    TEST(is_range(value_of(0, 0, 3), -4, 4));
    // Numbers that are not whole have no exact difference
    analyse("10 INPUT J,G:IF J<=G THEN END\n20 D=J-G\n");
    TEST(!value_of(0, 1, 0)->good);
    // The programs of a complex share the differences
    free_progs();
    add_prog("10 READ J,G:J=G+1:LOAD \"TWO\"\n20 DATA 1,5\n");
    add_prog("10 D=J-G\n");
    analyse_integers(progs, prog_count);
    TEST(is_range(value_of(1, 0, 0), 1, 1));
    // An index from the difference is within the array, as in a Shell sort
    analyse("10 N=100:DIM A(N):READ G:IF G<1 THEN END\n20 FOR I=G+1 TO N:J=I\n"
            "30 IF J<=G THEN 50\n40 A(J-G)=1:J=J-G:GOTO 30\n50 A(J)=1:NEXT\n60 DATA 1,50\n");
    TEST(element_of(3, 0)->analysis.in_bounds);
    TEST(element_of(4, 0)->analysis.in_bounds);
}

// FOR with a limit Y+C keeps the limit, so NEXT tells that the variable is
// at most the limit, and so how far it is from Y
static void test_limits(void)
{
    analyse("10 READ N:FOR I=1 TO N:FOR J=1 TO I:D=I-J:NEXT J,I\n20 DATA 1,9\n");
    TEST(is_range(value_of(0, 0, 3), 0, 8));
    // The loop is done once also when the limit is less than the start
    analyse("10 READ K:FOR J=1 TO K:D=K-J:NEXT\n20 DATA 0,5\n");
    TEST(is_range(value_of(0, 0, 2), -1, 4));
    // Y may change in the loop; the limit stays
    analyse("10 READ K:FOR J=1 TO K:K=K-3:D=K-J:NEXT\n20 DATA 10\n");
    TEST(value_of(0, 0, 3)->min_value < -2);
    // A GOSUB in the loop keeps it; RETURN in a subroutine with the loop
    // takes it away, as an earlier FOR of it may go on, with another limit
    analyse("10 READ K:FOR J=1 TO K:GOSUB 200:D=K-J:NEXT:END\n200 RETURN\n300 DATA 3,9\n");
    TEST(is_range(value_of(0, 0, 3), 0, 8));
    analyse("10 GOSUB 100:END\n100 READ K:FOR J=1 TO K:GOSUB 200:D=K-J:NEXT:RETURN\n"
            "200 RETURN\n300 DATA 3,9\n");
    TEST(value_of(0, 1, 3)->min_value < 0);
    // A number of DATA stops the widening, so the outer variable of two
    // loops, with a limit from READ, gets its bound back
    analyse("10 READ N:FOR I=1 TO N:FOR J=1 TO 3:E=I:NEXT J,I\n20 DATA 1,9\n");
    TEST(holds("E", 0, 9));
}

// The sum of two variables that are added is known too: IF narrows it, a
// value such as 10-X tells it, and a limit such as N-I in FOR J=0 TO N-I
// tells that I+J is at most N
static void test_sums(void)
{
    analyse("10 READ X,Y:IF X+Y>10 THEN END\n20 D=X+Y\n90 DATA 1,9\n");
    TEST(is_range(value_of(0, 1, 0), 2, 10));
    analyse("10 READ X:Y=10-X:D=X+Y:Y=Y+2:E=X+Y:READ Y:F=X+Y\n90 DATA 1,9\n");
    TEST(is_range(value_of(0, 0, 2), 10, 10));
    TEST(is_range(value_of(0, 0, 4), 12, 12));
    TEST(is_range(value_of(0, 0, 6), 2, 18));
    analyse("10 READ N:FOR I=0 TO N:FOR J=0 TO N-I:D=I+J:NEXT J,I\n90 DATA 1,9\n");
    TEST(is_range(value_of(0, 0, 3), 0, 9));
    // I may change in the loop; the limit stays
    analyse("10 READ N:FOR I=0 TO N:FOR J=0 TO N-I:I=I+1:D=I+J:NEXT J,I\n90 DATA 1,9\n");
    TEST(value_of(0, 0, 4)->max_value > 10);
}


// Bounds of numbers that are not whole, which only tell that a value is
// far from an overflow, and so are widened by the rounding
static void test_real(void)
{
    analyse("10 X=0\n20 X=X+0.5:IF X<10 THEN 20\n30 A=X/4:B=SIN(X)*X:C=INT(X*3)\n");
    const ast_stmt* stmt = progs[0]->lines.items[2]->stmts.first;
    const ast_known_real* r = &stmt->param.items[1]->known.number.real;
    // After the loop, X is from 10 to 10.5
    TEST(r->good && r->min_value <= 2.5 && r->min_value > 2.49 && r->max_value >= 2.625
         && r->max_value < 2.63);
    r = &stmt->next->param.items[1]->known.number.real;
    TEST(r->good && r->min_value <= -10.5 && r->max_value >= 10.5 && r->max_value < 10.6);
    TEST(holds("C", 0, 31));
    // A divisor that may be 0 gives no bounds
    analyse("10 READ D:A=1/D:DATA 0.5,-2\n");
    TEST(!progs[0]->lines.items[0]->stmts.first->next->param.items[1]->known.number.real.good);
    analyse("10 READ D:IF D>0.25 THEN A=1/D\n20 DATA -1,0.5,2\n");
    const ast_stmt* let = progs[0]->lines.items[0]->stmts.first->next->src.body.first;
    r = &let->param.items[1]->known.number.real;
    TEST(r->good && r->max_value >= 4 && r->max_value < 4.01);
}


// Tests of integers.c
void test_integers(void)
{
    test_variables();
    test_expressions();
    test_statements();
    test_complex();
    test_flow();
    test_division();
    test_bounds();
    test_pairs();
    test_limits();
    test_sums();
    test_real();
    free_progs();
}
