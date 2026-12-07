#ifndef AST_TYPES_H
#define AST_TYPES_H

// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif

#include <common.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>


// All types of the tree. An array that grows has the members 'count', 'cap'
// and 'items'
typedef struct ast_expr             ast_expr;
typedef struct ast_expr_array       ast_expr_array;
typedef struct ast_varref           ast_varref;
typedef union  ast_expr_src         ast_expr_src;
typedef struct ast_known_int        ast_known_int;
typedef struct ast_known_real       ast_known_real;
typedef struct ast_known_number     ast_known_number;
typedef struct ast_known_string     ast_known_string;
typedef union  ast_expr_known       ast_expr_known;
typedef struct ast_expr_analysis    ast_expr_analysis;
typedef struct ast_stmt             ast_stmt;
typedef struct ast_stmt_list        ast_stmt_list;
typedef union  ast_stmt_src         ast_stmt_src;
typedef struct ast_stmt_analysis    ast_stmt_analysis;
typedef struct ast_data_item        ast_data_item;
typedef struct ast_data_list        ast_data_list;
typedef struct ast_data_ref         ast_data_ref;
typedef struct ast_data_ref_array   ast_data_ref_array;
typedef struct ast_line             ast_line;
typedef struct ast_line_analysis    ast_line_analysis;
typedef struct ast_line_array       ast_line_array;
typedef struct ast_prog             ast_prog;
typedef struct ast_symbol           ast_symbol;
typedef struct ast_symbol_table     ast_symbol_table;
typedef struct ast_edge             ast_edge;
typedef struct ast_matches          ast_matches;
typedef struct ast_basic_block      ast_basic_block;
typedef struct ast_cfg              ast_cfg;
typedef struct ast_prog_analysis ast_prog_analysis;
typedef struct ast_complex          ast_complex;


typedef enum {
    r_undefined = 0,
    r_lineno,
    r_string,
    r_number,
    r_end_of_values,
} result_type;


typedef enum {
    v_undefined = 0,
    v_float,
    v_integer,
    v_string,
    v_float_array,
    v_integer_array,
    v_string_array,
    v_FN,               // A function defined by DEF FN
    v_end_of_values,
} varref_type;


typedef enum {
    e_undefined = 0,
    e_lineno,
    e_varref,
    e_number,
    e_string,
    // Unary operators: one sub-expression
    e_unary_plus,
    e_unary_minus,
    e_NOT,
    // Binary operators: two sub-expressions
    e_power,
    e_mul,
    e_div,
    e_add,
    e_concat,           // '+' on strings
    e_sub,
    e_eq,
    e_ne,
    e_lt,
    e_le,
    e_gt,
    e_ge,
    e_always_true,      // '<=>' on the C64: true, but both operands are evaluated
    e_AND,
    e_OR,
    // Call of a function defined by DEF FN: name in src.varref, one argument
    e_FN,
    // Only in the list of PRINT and CMD: separators, and TAB( and SPC( with one
    // argument. They have no value
    e_semicolon,
    e_comma,
    e_TAB,
    e_SPC,
    // Built-in functions
    e_ABS,
    e_ASC,
    e_ATN,
    e_CHR_dollar,
    e_COS,
    e_ENV_dollar,       // Ours: a variable of the environment
    e_EXP,
    e_FRE,
    e_INT,
    e_LEFT_dollar,
    e_LEN,
    e_LOG,
    e_MID_dollar,
    e_PEEK,
    e_POS,
    e_RIGHT_dollar,
    e_RND,
    e_SGN,
    e_SIN,
    e_SQR,
    e_STR_dollar,
    e_TAN,
    e_USR,
    e_VAL,
    // The reserved variables: the clock in jiffies, the clock as HHMMSS,
    // which LET may set, and the status of I/O
    e_TI,
    e_TI_dollar,
    e_ST,
    // Only in tests, see parser.parse.test_syntax: never supported
    e_test,
    e_end_of_values,
} expr_tag;


typedef enum {
    s_undefined = 0,
    s_fatal,            // Execution will terminate with error
    s_nop,              // Does nothing, eg. a line with only REM
    s_CLOSE,
    s_CLR,
    s_CMD,              // Parameters: the file number, then as for PRINT
    s_CONT,
    s_DEF,
    s_DATA,             // No parameters. Data: the items
    s_DIM,
    s_END,
    s_FOR,
    s_GET,
    s_GET_hash,
    s_GOSUB,
    s_GOTO,             // Also GO TO
    s_IF,               // Parameter: the condition. Body: the rest of the line
    s_INPUT,            // Parameters: the prompt, if any, as e_string, then the variables
    s_INPUT_hash,       // Parameters: the file number, then the variables
    s_LET,
    s_LIST,
    s_LOAD,
    s_NEW,
    s_NEXT,
    s_ON_GOSUB,         // Parameters: the number, then the line numbers
    s_ON_GOTO,          // Parameters: the number, then the line numbers
    s_OPEN,
    s_POKE,
    s_PRINT,            // Parameters: expressions, e_semicolon, e_comma, e_TAB, e_SPC
    s_PRINT_hash,       // Parameters: the file number, then as for PRINT
    s_READ,
    s_RESTORE,
    s_RETURN,
    s_RUN,
    s_SAVE,
    s_STOP,
    s_SYS,
    s_SYSTEM,           // Ours: a command for the system's shell
    s_VERIFY,
    s_WAIT,
    s_end_of_values,
} stmt_tag;


// A variable or a function defined by DEF FN, as written in the program.
// Its key identifies it: the normalized name with the type written as in the
// program, and "FN " before a function, so "AB", "AB%", "AB$", "AB(", "AB%(",
// "AB$(" and "FN AB" are all different. As the key is interned, it can be
// compared by pointer and used in a symtab
struct ast_varref {
    ustring     used_name;  // As the program wrote it
    ustring     normalized; // As it counts: the first two characters
    varref_type type;
    ustring     key;
};


// What the parser read for an expression, by 'tag'
union ast_expr_src {
    line_number lineno;     // e_lineno
    ast_varref  varref;     // e_varref, e_FN
};


// What is known about the value of a numeric expression as an integer. If
// 'good' is set, the value is always an integer between 'min_value' and
// 'max_value', and if 'got_value' is also set, it is always 'value'
struct ast_known_int {
    bool    good;
    bool    got_value;
    integer value;
    integer min_value;
    integer max_value;
};


// Bounds of the value of a numeric expression, which need not be whole: if
// 'good' is set, it is always between 'min_value' and 'max_value', which are
// finite, far from an overflow
struct ast_known_real {
    bool        good;
    floating    min_value;
    floating    max_value;
};


// What is known about the value of a numeric expression. If 'got_value' is
// set, it is always 'value', as for a literal
struct ast_known_number {
    bool            got_value;
    floating        value;
    ast_known_int   int_val;
    ast_known_real  real;       // Set by analyse_integers(), not for literals
};


// What is known about the value of a string expression. If 'got_value' is
// set, it is always 'value', as for a literal. Its length is between the
// minimum and maximum, counted in UTF-8 code units and in code points
struct ast_known_string {
    bool        got_value;
    char_range  value;
    size_t      min_units;
    size_t      max_units;
    size_t      min_codes;
    size_t      max_codes;
};


// What is known about the value of an expression, by 'result'
union ast_expr_known {
    ast_known_number    number;     // r_number
    ast_known_string    string;     // r_string
};


// Sub-expressions of an expression
struct ast_expr_array {
    size_t      count;
    size_t      cap;
    ast_expr**  items;
};


// Results of code analysis for an expression
struct ast_expr_analysis {
    ast_line*   target;     // e_lineno: the line it refers to, NULL if none
    ast_symbol* symbol;     // e_varref, e_FN: the variable or function
};


// An expression. 'src' is what the parser read; 'known' is what is known
// about the value, filled in by the parser for literals and by analysis
struct ast_expr {
    expr_tag            tag;
    result_type         result;
    ast_line*           line;       // The line it comes from, for messages
    size_t              source_pos; // Offset in ast_line.source where it begins
    ast_expr_array      arguments;  // Sub-expressions: operands, arguments or indices
    ast_expr_src        src;
    ast_expr_known      known;
    // 'analysis' is not for parsing, but used by code analysis
    ast_expr_analysis   analysis;
};


// A list of statements
struct ast_stmt_list {
    ast_stmt* first;
    ast_stmt* last;
    size_t         count;
};


// One item of DATA, as READ uses it. READ into a string variable uses 'text',
// and READ into a numeric variable uses 'number', which is only valid if
// 'is_number' is set, as on the C64 where READ otherwise stops with a syntax
// error. As for a number in an expression, 'number' tells if the value is
// also an integer
struct ast_data_item {
    char_range          text;       // As READ gives it to a string variable
    size_t              codes;      // Number of code points in 'text'
    bool                is_number;  // Can be read into a numeric variable
    ast_known_number    number;
};


// The items of one DATA statement
struct ast_data_list {
    size_t          count;
    size_t          cap;
    ast_data_item*  items;
};


// What the parser read for a statement, besides its parameters, by 'tag'
union ast_stmt_src {
    ast_stmt_list       body;   // s_IF: the rest of the line
    ast_data_list       data;   // s_DATA: the items
};


// What the analysis of the stack of FOR and GOSUB found that NEXT, for one
// of its variables, or RETURN can match. If 'known' is not set, the stack
// is not known, and it may be any FOR or GOSUB of the program
struct ast_matches {
    bool                known;
    bool                may_fail;   // It may find none, and stop with an error
    size_t              count;
    const ast_stmt**    stmts;      // The FOR or GOSUB statements
};


// Results of code analysis for a statement
struct ast_stmt_analysis {
    ast_basic_block* block;     // The basic block it is in
    ast_matches*    matches;    // NEXT: one for each variable, or one if it
                                // has none; RETURN: one. NULL if not reached
    bool            static_frame;   // FOR and GOSUB: its frame is not kept
                                    // on the stack at run time, as where
                                    // it is known everywhere
};


// A statement
struct ast_stmt {
    ast_stmt*               next;
    stmt_tag                tag;
    ast_line*               line;       // The line it comes from, for messages
    size_t                  source_pos; // Offset in ast_line.source where it begins
    ast_expr_array          param;
    ast_stmt_src            src;
    // 'analysis' is not for parsing, but used by code analysis
    ast_stmt_analysis       analysis;
};


// Results of code analysis for a line
struct ast_line_analysis {
    ast_prog*       owner;      // The program it belongs to
    size_t          index;      // Its place in owner->lines.items
    size_t          references; // Number of jumps to it
};


// A line of the program, or a line typed in without a line number
struct ast_line {
    mem_region          internal;
    mem_region*         region;
    const char*         source;
    // The line as LIST shows it, after the line number and its space:
    // keywords in upper case and in full ('?' is PRINT), names in upper case,
    // and the spaces after the line number gone. Strings, REM and DATA are as
    // written. Set by the parser; NULL if the line was not parsed from text
    const char*         listing;
    line_number         lineno;
    size_t              text_line;  // Its line in the text of the program it
                                    // was parsed from, counted from 1; 0 if
                                    // none
    ast_stmt_list       stmts;
    // 'analysis' is not for parsing, but used by code analysis
    ast_line_analysis   analysis;
};


// The lines of a program
struct ast_line_array {
    size_t      count;
    size_t      cap;
    ast_line**  items;      // Sorted by line number
};


// An item of DATA in the program, and the line it is on, for messages
struct ast_data_ref {
    const ast_data_item*    item;
    const ast_line*         line;
};


// All DATA items of a program
struct ast_data_ref_array {
    size_t          count;
    size_t          cap;
    ast_data_ref*   items;  // In the order READ takes them
};


// A variable or a function defined by DEF FN, as code analysis finds it,
// with the key of its ast_varref
struct ast_symbol {
    ast_symbol*     next;       // The next in order of first use
    ustring         key;
    ustring         normalized;
    varref_type     type;
    size_t          index;      // 0, 1, ... in order of first use
    const ast_expr* first_use;  // For messages
    size_t          uses;       // Number of e_varref or e_FN nodes
    size_t          dimensions; // Arrays: indices at the first use
    const ast_expr* dim;        // Arrays: the array in the first DIM in the
                                // text, NULL if none
    size_t          definitions;// v_FN: number of DEF FN
    ast_known_int   known;      // Numbers: what analyse_integers() found
                                // about every value of it in the program
                                // complex; not 'good' until then
};


// All symbols of a program, found by resolve_variables() in the analysis
// module, which sets 'resolved'
struct ast_symbol_table {
    bool            resolved;
    mem_region      region;     // The symbols are allocated here
    symtab          table;      // Indexed by the key
    ast_symbol*     first;      // In order of first use, linked by 'next'
    ast_symbol*     last;
    size_t          count;
};


// How control goes on from the end of a basic block, and the statements
// that do it
typedef enum {
    edge_undefined = 0,
    edge_fall,          // On to the next statement; also ON when the number
                        // is not among its line numbers
    edge_goto,          // GOTO, also in the body of IF, and ON ... GOTO
    edge_true,          // IF: the condition is true: the body
    edge_false,         // IF: the condition is false: the next line
    edge_loop,          // NEXT: the loop goes on, after its FOR
    edge_done,          // NEXT: the loop is done
    edge_call,          // GOSUB and ON ... GOSUB: to the subroutine
    edge_resume,        // GOSUB and ON ... GOSUB: on after the statement when
                        // the subroutine returns, and ON as for edge_fall
    edge_return,        // RETURN: after the GOSUB that called
    edge_run,           // RUN: start again from a line or from the beginning
    edge_cont,          // CONT in a running program: to itself, for ever
    edge_exit,          // The program ends: END, STOP, the end of the last
                        // line and others
    edge_error,         // The program stops with an error, as at a jump to a
                        // line that does not exist
    edge_end_of_values,
} edge_kind;


// An edge from the end of a basic block. 'target' is NULL where it is not a
// block: for edge_exit and edge_error, and for edge_loop and edge_return
// while it is not known where they go, so they must go through a dispatch
// at run time. Otherwise it is never NULL
struct ast_edge {
    edge_kind           kind;
    ast_basic_block*    target;
};


// A basic block: statements that always run together, one after the other.
// Control only comes in before the first and only leaves after the last,
// through the edges. 'stmts' are in program order, the order of
// ast_visit_stmts()
struct ast_basic_block {
    size_t              index;          // Its place in ast_cfg.blocks
    size_t              count;          // Number of statements
    ast_stmt**          stmts;
    size_t              edge_count;
    ast_edge*           edges;
    size_t              predecessors;   // Number of edges to it
    const ast_stmt*     return_point_of;// The FOR, GOSUB or ON ... GOSUB
                                        // right before it, where NEXT or
                                        // RETURN goes on; NULL if none
};


// The control flow graph of a program, found by build_cfg() in the analysis
// module, which sets 'built'. The blocks are in program order, and the
// program starts with the first, if any
struct ast_cfg {
    bool                built;
    mem_region          region;     // The blocks and their arrays are allocated here
    size_t              count;
    ast_basic_block**   blocks;
};


// Results of code analysis for a program
struct ast_prog_analysis {
    ast_data_ref_array  data;
    ast_symbol_table    symbols;
    ast_cfg             cfg;
};


// A program, as loaded from one file or typed in
struct ast_prog {
    ast_prog*               next;       // The next in ast_complex.list
    ustring                 name;       // Name used in eg. LOAD
    ustring                 open_path;  // Pathname actually used to open file
    ast_line_array          lines;
    // 'analysis' is not for parsing, but used by code analysis
    ast_prog_analysis       analysis;
};


// A program and the programs it loads
// TODO: Use 'progs' to avoid parsing the same file multiple times.
struct ast_complex {
    ast_prog*       primary;
    ast_prog*       list;       // All programs, newest first, linked by 'next'
    symtab          progs;      // Indexed by ast_prog.open_path
};


#endif // AST_TYPES_H
