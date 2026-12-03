#include <ast/expr.h>
#include <ast/line.h>
#include <ast/stmt.h>
#include <ast/types.h>
#include <common.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "test_ast.h"


// A new self-contained line, which is being built until ast_end_line()
ast_line* build_line(line_number lineno, const char* source)
{
    ast_line* line = ast_new_line(NULL, source);
    line->lineno = lineno;
    ast_begin_line(line);
    return line;
}


// A numeric literal at 'pos' with an integer value, as the parser makes it
ast_expr* build_num(integer value, size_t pos)
{
    ast_expr* expr = ast_new_expr(e_number, r_number);
    expr->source_pos = pos;
    ast_known_number* number = &expr->known.number;
    number->got_value = true;
    number->value = (floating)value;
    number->int_val.good = true;
    number->int_val.got_value = true;
    number->int_val.value = value;
    number->int_val.min_value = value;
    number->int_val.max_value = value;
    return expr;
}


// A string literal at 'pos' of ASCII characters, as the parser makes it
ast_expr* build_str(const char* text, size_t pos)
{
    ast_expr* expr = ast_new_expr(e_string, r_string);
    expr->source_pos = pos;
    ast_known_string* string = &expr->known.string;
    string->got_value = true;
    string->value = range_z(text);
    string->min_units = string->max_units = strlen(text);
    string->min_codes = string->max_codes = strlen(text);
    return expr;
}


// A variable or FN at 'pos' with a short name, which is also its normalized
// name; e_FN for v_FN, otherwise e_varref
ast_expr* build_var(const char* name, varref_type type, size_t pos)
{
    bool is_string = type == v_string || type == v_string_array;
    ast_expr* expr = ast_new_expr(type == v_FN ? e_FN : e_varref,
                                  is_string ? r_string : r_number);
    expr->source_pos = pos;
    expr->src.varref.used_name = ustr_get_z(name);
    expr->src.varref.normalized = ustr_get_z(name);
    expr->src.varref.type = type;
    expr->src.varref.key = ast_varref_key(&expr->src.varref);
    return expr;
}


// A line number at 'pos'
ast_expr* build_lineno(line_number lineno, size_t pos)
{
    ast_expr* expr = ast_new_lineno(lineno);
    expr->source_pos = pos;
    return expr;
}


// A node at 'pos' with one or two sub-expressions; the second may be NULL
ast_expr* build_node(expr_tag tag, result_type result, size_t pos, ast_expr* first,
                     ast_expr* second)
{
    ast_expr* expr = ast_new_expr(tag, result);
    expr->source_pos = pos;
    ast_add_expr(&expr->arguments, first);
    if (second) {
        ast_add_expr(&expr->arguments, second);
    }
    return expr;
}


// A statement at 'pos' with up to three parameters, which may be NULL from
// the end, added to 'list'
ast_stmt* build_stmt(ast_stmt_list* list, stmt_tag tag, size_t pos,
                     ast_expr* first, ast_expr* second, ast_expr* third)
{
    ast_stmt* stmt = ast_new_stmt(tag);
    stmt->source_pos = pos;
    ast_expr* params[3] = { first, second, third };
    for (size_t i = 0; i < 3 && params[i]; ++i) {
        ast_add_expr(&stmt->param, params[i]);
    }
    ast_add_stmt(list, stmt);
    return stmt;
}


// DATA at 'pos' with one item of ASCII characters, 'text', added to 'list'
ast_stmt* build_data(ast_stmt_list* list, size_t pos, const char* text)
{
    ast_stmt* stmt = build_stmt(list, s_DATA, pos, NULL, NULL, NULL);
    ast_data_item* item = ast_add_data_item(&stmt->src.data);
    item->text = range_z(text);
    item->codes = item->text.len;
    return stmt;
}
