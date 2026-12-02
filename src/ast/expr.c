#include <ast/expr.h>
#include <ast/init.h>
#include <ast/types.h>
#include <common.h>
#include <runtime.h>
#include <stdbool.h>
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


// Whether a variable of type 'type' is an array
static bool is_array(varref_type type)
{
    return type == v_float_array || type == v_integer_array || type == v_string_array;
}


// The key of a variable or function, see ast_varref
ustring ast_varref_key(const ast_varref* varref)
{
    char_buffer* key = &ast.key;
    cbuf_clear(key);
    if (varref->type == v_FN) {
        cbuf_putz(key, "FN ");
    }
    cbuf_putr(key, varref->normalized->text);
    switch (varref->type) {
        case v_integer:
        case v_integer_array:
            cbuf_putc(key, '%');
            break;
        case v_string:
        case v_string_array:
            cbuf_putc(key, '$');
            break;
        default:
            break;
    }
    if (is_array(varref->type)) {
        cbuf_putc(key, '(');
    }
    return ustr_get_r(cbuf_getr(key));
}
