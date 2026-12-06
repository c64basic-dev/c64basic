#ifndef ANALYSIS_STACK_H
#define ANALYSIS_STACK_H

// Outside the analysis module, <analysis.h> is included instead of this header
#if !defined(ANALYSIS_MODULE) && !defined(ANALYSIS_H)
    #error "Outside the analysis module, include <analysis.h>, not <analysis/...>"
#endif

#include <ast.h>


// Find what is on the stack of FOR and GOSUB at the start of each block of
// 'prog', whose control flow graph build_cfg() has made, and calls this. It
// follows the stack as the C64 keeps it: FOR removes a FOR of its variable,
// and those above it, before it puts itself on; NEXT looks down through FOR
// for its variable, or takes the FOR on top, and removes those above it;
// RETURN removes FOR down to the GOSUB on top, and that; RUN, CLR and LOAD
// empty it. The stacks are kept as a set of up to a few stacks for each
// block, each up to a few frames deep; more, as with a subroutine that calls
// itself, and the stack is not known there.
//
// The results are 'analysis.matches' of each NEXT and RETURN that is
// reached: which FOR or GOSUB it may match, and whether it may find none.
// And 'analysis.static_frame' of each FOR whose frame the generated code
// need not keep on the stack at run time: everything that looks at it is
// known, so NEXT can go straight back into its loop. That needs the stack
// known everywhere, the FOR at most once on any stack, every NEXT that may
// match it matching only it and always, every FOR above it where NEXT or
// FOR removes them also static, and every FOR of its variable static too,
// so that NEXT and FOR at run time, which only see the others, find the same.
//
// Likewise for GOSUB, not ON ... GOSUB: its frame need not be kept if it is
// at most once on any stack, every RETURN that may go back to it goes back
// only to it, and always, every FOR above it there is static, and no NEXT
// or FOR that stops at it, as on the C64, would find its FOR below it, as
// it would at run time if the GOSUB were not there
void analyse_stack(ast_prog* prog);


#endif // ANALYSIS_STACK_H
