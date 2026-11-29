#ifndef AST_TYPES_H
#define AST_TYPES_H

#include <common.h>
#include <runtime.h>
#include <stddef.h>


// Outside the ast module, <ast.h> is included instead of this header
#if !defined(AST_MODULE) && !defined(AST_H)
    #error "Outside the ast module, include <ast.h>, not <ast/...>"
#endif

typedef struct ast_expr             ast_expr;
typedef struct ast_expr_array       ast_expr_array;
typedef struct ast_line_struct      ast_line;
typedef struct ast_statement        ast_statement;
typedef struct ast_statement_list   ast_statement_list;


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
    e_end_of_values,
} expr_tag;


typedef enum {
    s_undefined = 0,
    s_fatal,            // Execution will terminate with error
    s_CLR,
    s_CONT,
    s_END,
    s_LET,
    s_LIST,
    s_RESTORE,
    s_RETURN,
    s_RUN,
    s_STOP,
    s_end_of_values,
} statement_tag;


struct ast_expr_array {
    size_t      count;
    size_t      cap;
    ast_expr**  elements;
};


struct ast_expr  {
    expr_tag        tag;
    result_type     result;
    ast_expr_array  arguments;  // if function
    union {
        line_number lineno;
        struct {
            bool        got_value;
            char_range  value;
            size_t      min_units;
            size_t      max_units;
            size_t      min_codes;
            size_t      max_codes;
        } string;
        struct {
            double value;
            struct {
                bool    got_int;
                bool    got_value;
                integer value;
                integer min_value;
                integer max_value;
            } int_val;
        } number;
        struct {
            ustring     used_name;
            ustring     normalized;
            varref_type type;
        } varref;
    } u;
};


struct ast_statement {
    ast_statement*  next;
    statement_tag   tag;
    ast_expr_array  param;
};


struct ast_statement_list {
    ast_statement* first;
    ast_statement* last;
    size_t         count;
};


struct ast_line_struct {
    mem_region          internal;
    mem_region*         region;
    const char*         source;
    line_number         lineno;
    ast_statement_list  statements;
};


#endif // AST_TYPES_H
