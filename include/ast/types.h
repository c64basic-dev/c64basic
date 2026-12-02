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


typedef struct ast_expr             ast_expr;
typedef struct ast_expr_array       ast_expr_array;
typedef struct ast_varref           ast_varref;
typedef union  ast_expr_src         ast_expr_src;
typedef struct ast_known_int        ast_known_int;
typedef struct ast_known_number     ast_known_number;
typedef struct ast_known_string     ast_known_string;
typedef union  ast_expr_known       ast_expr_known;
typedef struct ast_expr_analysis    ast_expr_analysis;
typedef struct ast_statement        ast_statement;
typedef struct ast_statement_list   ast_statement_list;
typedef union  ast_statement_src    ast_statement_src;
typedef struct ast_statement_analysis ast_statement_analysis;
typedef struct ast_data_item        ast_data_item;
typedef struct ast_data_list        ast_data_list;
typedef struct ast_data_ref         ast_data_ref;
typedef struct ast_data_ref_array   ast_data_ref_array;
typedef struct ast_line             ast_line;
typedef struct ast_line_analysis    ast_line_analysis;
typedef struct ast_line_array       ast_line_array;
typedef struct ast_program          ast_program;
typedef struct ast_program_analysis ast_program_analysis;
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
    s_VERIFY,
    s_WAIT,
    s_end_of_values,
} statement_tag;


// A variable as written in the program
struct ast_varref {
    ustring     used_name;  // As the program wrote it
    ustring     normalized; // The name that identifies the variable
    varref_type type;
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


// What is known about the value of a numeric expression. If 'got_value' is
// set, it is always 'value', as for a literal
struct ast_known_number {
    bool            got_value;
    floating        value;
    ast_known_int   int_val;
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
    ast_expr**  elements;
};


// Results of code analysis for an expression
struct ast_expr_analysis {
    ast_line*   target;     // e_lineno: the line it refers to, NULL if none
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
struct ast_statement_list {
    ast_statement* first;
    ast_statement* last;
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
union ast_statement_src {
    ast_statement_list  body;   // s_IF: the rest of the line
    ast_data_list       data;   // s_DATA: the items
};


// Results of code analysis for a statement
struct ast_statement_analysis {
    ast_statement* if_true;     // TODO: for the compiler's blocks
};


// A statement
struct ast_statement {
    ast_statement*          next;
    statement_tag           tag;
    ast_line*               line;       // The line it comes from, for messages
    size_t                  source_pos; // Offset in ast_line.source where it begins
    ast_expr_array          param;
    ast_statement_src       src;
    // 'analysis' is not for parsing, but used by code analysis
    ast_statement_analysis  analysis;
};


// Results of code analysis for a line
struct ast_line_analysis {
    ast_program*    owner;      // The program it belongs to
    size_t          index;      // Its place in owner->lines.array
    size_t          references; // Number of jumps to it
};


// A line of the program, or a line typed in without a line number
struct ast_line {
    mem_region          internal;
    mem_region*         region;
    const char*         source;
    line_number         lineno;
    ast_statement_list  statements;
    // 'analysis' is not for parsing, but used by code analysis
    ast_line_analysis   analysis;
};


// The lines of a program
struct ast_line_array {
    size_t      cap;        // Allocated size of 'array'
    size_t      size;       // Number of lines in 'array'
    ast_line**  array;      // Sorted by line number
};


// An item of DATA in the program, and the line it is on, for messages
struct ast_data_ref {
    const ast_data_item*    item;
    const ast_line*         line;
};


// All DATA items of a program
struct ast_data_ref_array {
    size_t          cap;
    size_t          count;
    ast_data_ref*   refs;   // In the order READ takes them
};


// Results of code analysis for a program
struct ast_program_analysis {
    ast_data_ref_array  data;
};


// A program, as loaded from one file or typed in
struct ast_program {
    ast_program*            next;       // The next in ast_complex.list
    ustring                 name;       // Name used in eg. LOAD
    ustring                 open_path;  // Pathname actually used to open file
    ast_line_array          lines;
    // 'analysis' is not for parsing, but used by code analysis
    ast_program_analysis    analysis;
};


// A program and the programs it loads
// TODO: Use 'programs' to avoid parsing the same file multiple times.
struct ast_complex {
    ast_program*    primary;
    ast_program*    list;       // All programs, newest first, linked by 'next'
    symtab          programs;   // Indexed by ast_program.open_path
};


#endif // AST_TYPES_H
