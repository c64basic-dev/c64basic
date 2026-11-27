#include "parser/ast.h"
#include <runtime.h>
#include <common/alloc.h>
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


const char* statement_name(statement_tag tag)
{
    switch (tag) {
        case s_fatal  : return "fatal";
        case s_CLR    : return "CLR";
        case s_CONT   : return "CONT";
        case s_END    : return "END";
        case s_LIST   : return "LIST";
        case s_RESTORE: return "RESTORE";
        case s_RETURN : return "RETURN";
        case s_RUN    : return "RUN";
        case s_STOP   : return "STOP";
        default       : return "(undefined)";
    }
}


const char* expr_name(expr_tag tag)
{
    switch (tag) {
        case e_line_number: return "line_number";
        default           : return "(undefined)";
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
            list->last  = stmt;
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
            array->cap = cap;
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


ast_expr* ast_new_expr(expr_tag tag)
{
    ast_expr* expr  = region_object(&parser.parse.line->region, ast_expr);
    expr->tag = tag;
    return expr;
}


ast_expr* ast_new_lineno(line_number lineno)
{
    ast_expr* expr  = ast_new_expr(e_line_number);
    expr->u.lineno = lineno;
    return expr;
}


