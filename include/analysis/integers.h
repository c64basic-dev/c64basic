#ifndef ANALYSIS_INTEGERS_H
#define ANALYSIS_INTEGERS_H

// Outside the analysis module, <analysis.h> is included instead of this header
#if !defined(ANALYSIS_MODULE) && !defined(ANALYSIS_H)
    #error "Outside the analysis module, include <analysis.h>, not <analysis/...>"
#endif

#include <ast.h>
#include <stddef.h>


// Find which numeric variables, arrays and expressions only ever hold whole
// numbers, and between which bounds, in the 'count' programs of a program
// complex, which share their variables: 'progs[0]' and the programs it
// loads. Each must have been analysed by resolve_variables() and
// collect_data(). The results are 'known' of each numeric symbol, and
// 'known.number.int_val' of each numeric expression.
//
// It follows the control flow graph of build_cfg(), which each program must
// have: the ranges of the variables at the start of each block. A variable
// is 0 at the start, and after CLR and RUN. IF narrows the variables it
// compares on each of its edges, as IF K<1000 gives K at most 999, also
// through X+C, X-C, C*X and X+X, as IF I+I>N gives I at most N/2; NEXT adds
// the step of each FOR it may belong to, and narrows by its limit; RETURN
// goes on after each GOSUB from whose subroutine it can be reached; LOAD
// starts every program of the complex with the variables it has; FN computes
// its bodies with the argument as the parameter. The checks of a statement
// tell what holds after it: a divisor is not 0, so a division by a value
// that is always 0 stops the program there; the number of SQR is not
// negative, that of LOG greater than 0, and an index not negative.
// INT(A/B) of whole numbers, where B has one sign, is whole with bounds:
// within 2^53 it is exactly A divided by B rounded down.
//
// It also follows the shape of each array used with the same number of
// indices in all the programs: whether it exists, and the bound of each
// index. It does not at the start and after CLR and RUN, where a use makes
// it with the bound 10; DIM makes it with its bounds. An element where the
// array surely exists, and each index is from 0 to the smallest bound it
// can have there, gets 'analysis.in_bounds', at all places it is reached,
// so it can be found without a check.
//
// It also follows the difference X-Y and the sum X+Y of each pair of
// numeric variables that the programs compare, also as X+C1 to Y+C2, add
// or subtract, but not of a parameter of DEF FN. IF narrows them, as
// IF J<=G tells that J-G is at least 1 where it is false, and X-Y and X+Y
// have their bounds where X and Y are whole. Setting X or Y changes them,
// by what the value tells: X=X-G moves X-Y by -G, X=Y+5 makes it 5,
// Y=10-X makes X+Y 10, and NEXT moves them by the step. A FOR with a limit
// of variables, as Y+C or N-I, keeps the limit, so NEXT tells that its
// variable is at most it: in FOR J=1 TO I, J-I is at most 0 when the loop
// goes on, and in FOR J=0 TO N-I, I+J at most N. A RETURN forgets the
// limits of the FOR a subroutine may reach.
//
// Numbers that are not whole get bounds too, widened by more than the
// rounding of each operation and kept only within 1E300: they tell that a
// value is far from an overflow, and that a divisor is never 0.
//
// The analysis first finds a fixed point, where a bound that keeps moving is
// widened to the next whole number in the program or its DATA, or one off
// it, and else to no bound, so it ends; then rounds without widening narrow
// it again. A bound is only kept within 2^53, where every whole number is
// exact as a floating point number; beyond that, it is no bound.
//
// The results are what is known about each numeric expression where it is,
// 'known.number.int_val' and 'known.number.real',
// nothing where the program never comes, and for each variable, all the
// values it takes anywhere. "Integer" means that the value is always a whole
// number, as a floating point number or as an integer variable, not that it
// fits in a C integer
void analyse_integers(ast_prog* const* progs, size_t count);


#endif // ANALYSIS_INTEGERS_H
