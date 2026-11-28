#ifndef PARSER_AST_H
#define PARSER_AST_H


#include "common/ustring.h"
#include <runtime/ostream.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>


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
} result_type;


typedef enum {
    v_undefined = 0,
    v_float,
    v_integer,
    v_string,
    v_float_array,
    v_integer_array,
    v_string_array,
} varref_type;


typedef enum {
    e_undefined = 0,
    e_lineno,
    e_varref,
    e_number,
    e_string,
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
    const char*         source;
    line_number         lineno;
    mem_region          region;
    ast_statement_list  statements;
};


// For debugging
const char* s_name(statement_tag tag);
const char* e_name(expr_tag tag);
const char* r_name(result_type type);
const char* v_name(varref_type type);


// For construction
void ast_start(const char* source);
void ast_add_statement(ast_statement* stmt);
void ast_add_expr(ast_expr_array* array, ast_expr* expr);
ast_statement* ast_new_statement(statement_tag tag);
ast_expr* ast_new_expr(expr_tag tag, result_type result);
ast_expr* ast_new_lineno(line_number lineno);


#endif // PARSER_AST_H
