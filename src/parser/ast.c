#include "parser/ast.h"
#include <runtime.h>
#include <parser/init.h>
#include <parser/lex.h>
#include <parser/parse.h>
#include <assert.h>


static char* copy_first_line(ast_line* line, const char* str)
{
    const char* end = skip_to_eol(str);
    size_t len = end - str;
    return region_copy_n(&line->region, str, len);
}


static void free_line(ast_line* line)
{
    if (line) {
        region_free_all(&line->region);
        xfree(line);
    }
}


const char* s_name(statement_tag tag)
{
    switch (tag) {
        case s_undefined: return "(undefined)";
        case s_fatal    : return "fatal";
        case s_CLR      : return "CLR";
        case s_CONT     : return "CONT";
        case s_END      : return "END";
        case s_LET      : return "LET";
        case s_LIST     : return "LIST";
        case s_RESTORE  : return "RESTORE";
        case s_RETURN   : return "RETURN";
        case s_RUN      : return "RUN";
        case s_STOP     : return "STOP";
        default         : return "(bad)";
    }
}


const char* e_name(expr_tag tag)
{
    switch (tag) {
        case e_undefined: return "(undefined)";
        case e_lineno   : return "lineno";
        case e_varref   : return "varref";
        case e_number   : return "number";
        default         : return "(bad)";
    }
}


const char* r_name(result_type type)
{
    switch (type) {
        case r_undefined: return "(undefined)";
        case r_lineno   : return "lineno";
        case r_string   : return "string";
        case r_number   : return "number";
        default         : return "(bad)";
    }
}


const char* v_name(varref_type type)
{
    switch (type) {
        case v_float        : return "float";
        case v_integer      : return "integer";
        case v_string       : return "string";
        case v_float_array  : return "float_array";
        case v_integer_array: return "integer_array";
        case v_string_array : return "string_array";
        default             : return "(undefined)";
    }
}


void ast_start(const char* source)
{
    ast_line* line = xcalloc_object(ast_line);
    line->region.block_size = 1024;
    line->lineno = NO_LINE_NUMBER;
    free_line(parser.parse.line);
    line->source = copy_first_line(line, source);
    parser.parse.line = line;
}


void ast_add_statement(ast_statement* stmt)
{
    if (stmt) {
        ast_statement_list* list = &parser.parse.line->statements;
        if (list->first) {
            list->last->next = stmt;
        } else {
            list->first = stmt;
        }
        list->last = stmt;
        ++list->count;
    }
}


void ast_add_expr(ast_expr_array* array, ast_expr* expr) 
{
    size_t count = array->count;
    size_t cap = array->cap;
    if (count == cap) {
        if (cap == 0) {
            cap = 4;
            array->elements = region_array(&parser.parse.line->region, ast_expr*, cap);
        } else {
            cap *= 2;
            ast_expr** new_elements = region_array(&parser.parse.line->region, ast_expr*, cap);
            memcpy(new_elements, array->elements, count * sizeof(ast_expr*));
            array->elements = new_elements;
        }
        array->cap = cap;
    }
    array->elements[array->count++] = expr;
}


ast_statement* ast_new_statement(statement_tag tag)
{
    ast_statement* stmt = region_object(&parser.parse.line->region, ast_statement);
    stmt->tag = tag;
    return stmt;
}


ast_expr* ast_new_expr(expr_tag tag, result_type result)
{
    ast_expr* expr  = region_object(&parser.parse.line->region, ast_expr);
    expr->tag = tag;
    expr->result = result;
    return expr;
}


ast_expr* ast_new_lineno(line_number lineno)
{
    ast_expr* expr  = ast_new_expr(e_lineno, r_lineno);
    expr->u.lineno = lineno;
    return expr;
}
