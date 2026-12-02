#include <ast/expression.h>
#include <ast/init.h>
#include <runtime.h>
#include <stdint.h>
#include <string.h>


ast_expr* ast_new_expr(expr_tag tag, result_type result)
{
    ast_expr* expr  = region_object(ast.region, ast_expr);
    expr->tag = tag;
    expr->result = result;
    expr->line = ast.line;
    if (result == r_string) {
        expr->known.string.max_units = SIZE_MAX;
        expr->known.string.max_codes = SIZE_MAX;
    }
    return expr;
}


ast_expr* ast_new_lineno(line_number lineno)
{
    ast_expr* expr  = ast_new_expr(e_lineno, r_lineno);
    expr->src.lineno = lineno;
    return expr;
}


void ast_add_expr(ast_expr_array* array, ast_expr* expr) 
{
    size_t count = array->count;
    size_t cap = array->cap;
    if (count == cap) {
        if (cap == 0) {
            cap = 4;
            array->elements = region_array(ast.region, ast_expr*, cap);
        } else {
            cap *= 2;
            ast_expr** new_elements = region_array(ast.region, ast_expr*, cap);
            memcpy(new_elements, array->elements, count * sizeof(ast_expr*));
            array->elements = new_elements;
        }
        array->cap = cap;
    }
    array->elements[array->count++] = expr;
}
