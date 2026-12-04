#ifndef AST_INFO_H
#define AST_INFO_H

// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif

#include "types.h"
#include <stdbool.h>


// The parameters of a statement and the arguments of an expression are
// described by a string with one letter per element of the array:
//
//   N  a numeric expression
//   S  a string expression
//   ?  an expression of either type
//   =  an expression of the same type as the element before it
//   Q  a string literal (e_string), as the prompt of INPUT
//   L  a line number (e_lineno)
//   V  a variable or an array element (e_varref), or TI$, which LET may set
//   F  a simple floating point variable (e_varref), as the parameter of FN
//   C  a simple numeric variable (e_varref), floating point or integer, as
//      in FOR and NEXT
//   P  an item of the list of PRINT: an expression, e_semicolon, e_comma,
//      e_TAB or e_SPC
//   D  the head of DEF FN: e_FN with an F as its argument
//
// and these, which tell how the letters are matched:
//
//   |  the rest may be left out, from any point: "N|NNS" is N, followed by
//      any beginning of NNS
//   *  the letter before it, any number of times, also none
//   /  separates alternatives; the first that matches is used


// A statement: its name, as in dumps, and its parameters
typedef struct {
    stmt_tag        tag;
    const char*     name;
    const char*     param;      // NULL for s_undefined
} ast_stmt_info;


// An expression: its name, as in dumps, the type of its value and its
// arguments. The type is 'N' for r_number, 'S' for r_string, 'L' for
// r_lineno, '-' for no value (r_undefined), and '*' where it depends on the
// node: the type of the variable for e_varref, and of the operand for
// e_unary_plus
typedef struct {
    expr_tag        tag;
    const char*     name;
    char            result;
    const char*     arguments;  // NULL for e_undefined
} ast_expr_info;


// The description of a tag, NULL if the tag is not valid in a tree
const ast_stmt_info* ast_stmt_info_of(stmt_tag tag);
const ast_expr_info* ast_expr_info_of(expr_tag tag);


// The name of a tag, "(undefined)" for the undefined tag and "(bad)" for one
// out of range
const char* ast_stmt_name(stmt_tag tag);
const char* ast_expr_name(expr_tag tag);


// Whether a variable of type 'type' is an array
bool ast_is_array(varref_type type);


// The suffix of the name of a variable of type 'type': "%" for integers, "$"
// for strings, and "" for floating point and FN
const char* ast_type_suffix(varref_type type);


#endif // AST_INFO_H
