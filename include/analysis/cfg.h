#ifndef ANALYSIS_CFG_H
#define ANALYSIS_CFG_H

// Outside the analysis module, <analysis.h> is included instead of this header
#if !defined(ANALYSIS_MODULE) && !defined(ANALYSIS_H)
    #error "Outside the analysis module, include <analysis.h>, not <analysis/...>"
#endif

#include <ast.h>
#include <common.h>


// Divide 'prog' into basic blocks and find the edges between them: its control
// flow graph, in prog->analysis.cfg, and the block of every statement.
// resolve_lines() must have been run first. It can be run again whenever the
// program has changed.
//
// A block begins at the first statement of the program, at every statement
// that a jump goes to (always the first of a line), at the body of IF, and
// after FOR, GOSUB and ON ... GOSUB, where NEXT and RETURN go on. It ends
// after any statement that does anything but go on to the next one.
//
// GOSUB is taken to return: it has an edge to the subroutine and one to the
// statement after it. NEXT and RETURN have edges with no target; where they
// may go, analyse_stack() finds, which build_cfg() runs at the end
void build_cfg(ast_prog* prog);


// Write the control flow graph of 'prog', which build_cfg() must have made:
// for each block a heading with where it is entered from, its statements
// with their line numbers and text, and its edges, eg.
//
//   B1  from B0; return point of FOR in line 10
//       20  UP=I/2
//       30  FOR J=2 TO UP
//           fall -> B2
//
// A target that is not known yet is written as '?'
void dump_cfg(char_buffer* out, const ast_prog* prog);


// The name of an edge kind, as in dump_cfg(): "fall", "goto" and so on;
// "(undefined)" for edge_undefined and "(bad)" for one out of range
const char* edge_name(edge_kind kind);


#endif // ANALYSIS_CFG_H
