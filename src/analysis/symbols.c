#include <analysis/symbols.h>
#include <ast.h>
#include <common.h>
#include <runtime.h>
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>


// Whether a variable of type 'type' is an array
static bool is_array(varref_type type)
{
    return type == v_float_array || type == v_integer_array || type == v_string_array;
}


// Warn about 'expr', an array used with another number of indices than at
// the first use of 'symbol'
static void warn_indices(const ast_expr* expr, const ast_symbol* symbol)
{
    const ast_expr* first = symbol->first_use;
    size_t count = expr->arguments.count;
    location loc = { ast_prog_file(), expr->line->lineno };
    msg_begin(msg_class_warning, &loc);
    msg_prog_line(expr->line->source, expr->source_pos);
    const char* suffix = "";
    if (symbol->type == v_integer_array) {
        suffix = "%";
    } else if (symbol->type == v_string_array) {
        suffix = "$";
    }
    msg_print("$R$Z() has $N $Z here, but $N in line $L",
        expr->src.varref.used_name->text, suffix, count, count == 1 ? "index" : "indices",
        symbol->dimensions, first->line->lineno);
    msg_report();
}


// The symbol of 'expr', an e_varref or e_FN, added to ast.current if new
static ast_symbol* find_symbol(const ast_expr* expr)
{
    ast_symbol_table* symbols = &ast.current->analysis.symbols;
    ustring key = expr->src.varref.key;
    void** value = symtab_find_or_insert(&symbols->table, key);
    if (*value) {
        return (ast_symbol*)*value;
    }
    ast_symbol* symbol = region_object(&symbols->region, ast_symbol);
    symbol->key = key;
    symbol->normalized = expr->src.varref.normalized;
    symbol->type = expr->src.varref.type;
    symbol->index = symbols->count++;
    symbol->first_use = expr;
    symbol->dimensions = expr->arguments.count;
    if (symbols->last) {
        symbols->last->next = symbol;
    } else {
        symbols->first = symbol;
    }
    symbols->last = symbol;
    *value = symbol;
    return symbol;
}


// Set the symbols of 'expr' and its sub-expressions. 'definition' is set for
// the head of DEF FN
static void resolve_expr(ast_expr* expr, bool definition)
{
    if (expr->tag == e_varref || expr->tag == e_FN) {
        ast_symbol* symbol = find_symbol(expr);
        expr->analysis.symbol = symbol;
        ++symbol->uses;
        if (definition) {
            ++symbol->definitions;
        }
        if (is_array(symbol->type) && expr->arguments.count != symbol->dimensions) {
            warn_indices(expr, symbol);
        }
    }
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        resolve_expr(expr->arguments.elements[i], false);
    }
}


// Set the symbols in the parameters of a statement
static void resolve_variables_stmt(ast_stmt* stmt)
{
    for (size_t i = 0; i < stmt->param.count; ++i) {
        resolve_expr(stmt->param.elements[i], stmt->tag == s_DEF && i == 0);
    }
}


// Find all symbols of ast.current
void resolve_variables(void)
{
    assert(ast.current);
    ast_symbol_table* symbols = &ast.current->analysis.symbols;
    symtab_free(&symbols->table);
    region_free_all(&symbols->region);
    symbols->first = NULL;
    symbols->last = NULL;
    symbols->count = 0;
    symbols->resolved = true;
    ast_visit_stmts(resolve_variables_stmt);

    for (const ast_symbol* symbol = symbols->first; symbol; symbol = symbol->next) {
        if (symbol->type == v_FN && symbol->definitions == 0) {
            const ast_expr* expr = symbol->first_use;
            location loc = { ast_prog_file(), expr->line->lineno };
            msg_begin(msg_class_warning, &loc);
            msg_prog_line(expr->line->source, expr->source_pos);
            msg_print("FN $R is not defined by DEF FN anywhere", expr->src.varref.used_name->text);
            msg_report();
        }
    }
}
