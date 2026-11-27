#ifndef PARSER_AST_H
#define PARSER_AST_H


#include <runtime/ostream.h>
#include <common/alloc.h>
#include <stddef.h>


typedef struct ast_expr             ast_expr;
typedef struct ast_expr_array       ast_expr_array;
typedef struct ast_line_struct      ast_line;
typedef struct ast_statement        ast_statement;
typedef struct ast_statement_list   ast_statement_list;


typedef enum {
    e_line_number = 1,
} expr_tag;


typedef enum {
    s_fatal,    // Execution will terminate with error
    s_CLR,
    s_CONT,
    s_END,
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
    ast_expr_array  arguments;  // if function
    union {
        line_number lineno;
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
const char* statement_name(statement_tag tag);
const char* expr_name(expr_tag tag);


// For construction
void ast_start(const char* source);
void ast_add_statement(ast_statement* stmt);
void ast_add_expr(ast_expr_array* array, ast_expr* expr);
ast_statement* ast_new_statement(statement_tag tag);
ast_expr* ast_new_expr(expr_tag tag);
ast_expr* ast_new_lineno(line_number lineno);


#endif // PARSER_AST_H
