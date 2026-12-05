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
// This is the first step: one result for each variable over the whole
// program, not one for each place in it, so a condition such as IF A<10
// tells nothing. A variable is 0 before it is set, and after CLR. The
// analysis finds a fixed point: every assignment, FOR, READ, INPUT, GET and
// call of FN widens the result of its variable until nothing changes. A
// bound that keeps moving is widened to no bound after a few rounds, so it
// ends. A bound is only kept within 2^53, where every whole number is exact
// as a floating point number; beyond that, it is no bound. "Integer" means
// that the value is always a whole number, as a floating point number or as
// an integer variable, not that it fits in a C integer
void analyse_integers(ast_prog* const* progs, size_t count);


#endif // ANALYSIS_INTEGERS_H
