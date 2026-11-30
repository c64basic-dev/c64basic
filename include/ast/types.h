#ifndef AST_TYPES_H
#define AST_TYPES_H

#include <common.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>


// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif

typedef struct ast_expr             ast_expr;
typedef struct ast_expr_if_string   ast_expr_if_string;
typedef struct ast_expr_if_number   ast_expr_if_number;
typedef struct ast_expr_if_varref   ast_expr_if_varref;
typedef struct ast_expr_array       ast_expr_array;
typedef struct ast_line             ast_line;
typedef struct ast_statement        ast_statement;
typedef struct ast_statement_list   ast_statement_list;
typedef struct ast_program          ast_program;
typedef struct ast_complex          ast_complex;
typedef struct ast_data_item        ast_data_item;
typedef struct ast_data_list        ast_data_list;
typedef struct ast_data_ref         ast_data_ref;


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
    // Call of a function defined by DEF FN: name in u.varref, one argument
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


struct ast_expr_if_string {
    bool        got_value;
    char_range  value;
    size_t      min_units;
    size_t      max_units;
    size_t      min_codes;
    size_t      max_codes;
};


 struct ast_expr_if_number {
    bool     got_value;
    floating value;
    struct {
        bool    good;
        bool    got_value;
        integer value;
        integer min_value;
        integer max_value;
    } int_val;
};


struct ast_expr_if_varref {
    ustring     used_name;
    ustring     normalized;
    varref_type type;
} ;


struct ast_expr_array {
    size_t      count;
    size_t      cap;
    ast_expr**  elements;
};


struct ast_expr  {
    expr_tag        tag;
    result_type     result;
    ast_line*       line;       // The line it comes from, for messages
    size_t          source_pos; // Offset in ast_line.source where it begins
    ast_expr_array  arguments;  // Sub-expressions: operands, arguments or indices
    union {
        line_number         lineno;
        ast_expr_if_string  string;
        ast_expr_if_number  number;
        ast_expr_if_varref  varref;
    } u;
    // 'analysis' is not for parsing, but used by code analysis
    struct {
        ast_line*   target;     // e_lineno: the line it refers to, NULL if none
    } analysis;
};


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
    ast_expr_if_number  number;
};


struct ast_data_list {
    size_t          count;
    size_t          cap;
    ast_data_item*  items;
};


struct ast_statement {
    ast_statement*  next;
    statement_tag   tag;
    ast_line*       line;       // The line it comes from, for messages
    size_t          source_pos; // Offset in ast_line.source where it begins
    ast_expr_array  param;
    union {
        ast_statement_list  body;   // s_IF: the rest of the line
        ast_data_list       data;   // s_DATA: the items
    } u;
    // 'analysis' is not for parsing, but used by code analysis
    struct {
        ast_statement* if_when_then;  // TODO: for the compiler's blocks
    } analysis;
};


struct ast_line {
    mem_region          internal;
    mem_region*         region;
    const char*         source;
    line_number         lineno;
    ast_statement_list  statements;
    // 'analysis' is not for parsing, but used by code analysis
    struct {
        ast_program*    owner;      // The program it belongs to
        size_t          index;      // Its place in owner->lines.array
        size_t          references; // Number of jumps to it
    } analysis;
};


// An item of DATA in the program, and the line it is on, for messages
struct ast_data_ref {
    const ast_data_item*    item;
    const ast_line*         line;
};


struct ast_program {
    ustring         name;       // Name used in eg. LOAD
    ustring         open_path;  // Pathname actually used to open file
    struct {
        size_t      cap;        // Allocated size of 'array'
        size_t      size;       // Number of lines in 'array'
        ast_line**  array;      // Sorted by line number
    } lines;
    // 'analysis' is not for parsing, but used by code analysis
    struct {
        struct {
            size_t          cap;
            size_t          count;
            ast_data_ref*   refs;   // All DATA items in the order READ takes them
        } data;
    } analysis;
};


struct ast_complex {
    ast_program*    primary;
    symtab          programs;   // Indexed by ast_program.open_path
};


#endif // AST_TYPES_H
