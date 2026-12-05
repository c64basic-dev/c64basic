#include <analysis/symbols.h>
#include <ast.h>
#include <common.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>


// What resolve_variables() works on
typedef struct {
    ast_prog*   prog;
    bool        warn;       // Whether to write warnings
} resolver;


// Begin a warning at 'expr' in the program of 'r'
static void begin_warning(const resolver* r, const ast_expr* expr)
{
    location loc = { ast_prog_file(r->prog), expr->line->lineno };
    msg_begin(msg_class_warning, &loc);
    msg_prog_line(expr->line->source, expr->source_pos);
}


// Warn about 'expr', an array used with another number of indices than at
// the first use of 'symbol'
static void warn_indices(const resolver* r, const ast_expr* expr, const ast_symbol* symbol)
{
    size_t count = expr->arguments.count;
    begin_warning(r, expr);
    msg_print("$R$Z() has $N $Z here, but $N in line $L",
        expr->src.varref.used_name->text, ast_type_suffix(symbol->type), count,
        count == 1 ? "index" : "indices", symbol->dimensions, symbol->first_use->line->lineno);
    msg_report();
}


// Warn about 'expr', an array in DIM after 'symbol' is dimensioned or used
static void warn_dim(const resolver* r, const ast_expr* expr, const ast_symbol* symbol)
{
    begin_warning(r, expr);
    char_range name = expr->src.varref.used_name->text;
    const char* suffix = ast_type_suffix(symbol->type);
    if (symbol->dim) {
        msg_print("$R$Z() is dimensioned again, first in line $L",
            name, suffix, symbol->dim->line->lineno);
    } else {
        msg_print("$R$Z() is dimensioned after its use in line $L",
            name, suffix, symbol->first_use->line->lineno);
    }
    msg_report();
}


// The symbol of 'expr', an e_varref or e_FN, added to 'prog' if new
static ast_symbol* find_symbol(ast_prog* prog, const ast_expr* expr)
{
    ast_symbol_table* symbols = &prog->analysis.symbols;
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
    symbol->known.good = false;
    symbol->known.got_value = false;
    symbol->known.value = 0;
    symbol->known.min_value = INTEGER_MIN;
    symbol->known.max_value = INTEGER_MAX;
    if (symbols->last) {
        symbols->last->next = symbol;
    } else {
        symbols->first = symbol;
    }
    symbols->last = symbol;
    *value = symbol;
    return symbol;
}


// Set the symbol of 'expr', an e_varref or e_FN, and count the use
static ast_symbol* resolve_use(const resolver* r, ast_expr* expr)
{
    ast_symbol* symbol = find_symbol(r->prog, expr);
    expr->analysis.symbol = symbol;
    ++symbol->uses;
    return symbol;
}


// Set the symbol of a node of an expression for the resolver 'user', if it
// is a variable or FN, and count the use. Called before its sub-expressions,
// so symbols come in the order they are read
static void resolve_expr(void* user, ast_expr* expr)
{
    const resolver* r = (const resolver*)user;
    if (expr->tag == e_varref || expr->tag == e_FN) {
        ast_symbol* symbol = resolve_use(r, expr);
        if (r->warn && ast_is_array(symbol->type) && expr->arguments.count != symbol->dimensions) {
            warn_indices(r, expr, symbol);
        }
    }
}


// Set the symbol of 'expr', a parameter of DIM, and those of its indices. A
// DIM of an array that is already dimensioned or used gets the warning for
// that, which tells more than one about the number of indices
static void resolve_dim(const resolver* r, ast_expr* expr)
{
    ast_symbol* symbol = resolve_use(r, expr);
    if (ast_is_array(symbol->type)) {
        if (symbol->first_use != expr) {
            if (r->warn) {
                warn_dim(r, expr, symbol);
            }
        }
        if (!symbol->dim) {
            symbol->dim = expr;
        }
    }
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        ast_visit_expr(expr->arguments.items[i], resolve_expr, NULL, (void*)r);
    }
}


// Set the symbols in the parameters of a statement for the resolver 'user'.
// The head of DEF FN defines its function
static void resolve_variables_stmt(void* user, ast_stmt* stmt)
{
    const resolver* r = (const resolver*)user;
    for (size_t i = 0; i < stmt->param.count; ++i) {
        if (stmt->tag == s_DIM) {
            resolve_dim(r, stmt->param.items[i]);
        } else {
            ast_visit_expr(stmt->param.items[i], resolve_expr, NULL, user);
        }
    }
    if (stmt->tag == s_DEF) {
        ++stmt->param.items[0]->analysis.symbol->definitions;
    }
}


// Find all symbols of 'prog'
void resolve_variables(ast_prog* prog, bool warn)
{
    ast_symbol_table* symbols = &prog->analysis.symbols;
    symtab_free(&symbols->table);
    region_free_all(&symbols->region);
    symbols->first = NULL;
    symbols->last = NULL;
    symbols->count = 0;
    symbols->resolved = true;
    resolver r = { prog, warn };
    ast_visit_stmts(prog, resolve_variables_stmt, &r);

    if (!warn) {
        return;
    }
    for (const ast_symbol* symbol = symbols->first; symbol; symbol = symbol->next) {
        if (symbol->type == v_FN && symbol->definitions == 0) {
            const ast_expr* expr = symbol->first_use;
            begin_warning(&r, expr);
            msg_print("FN $R is not defined by DEF FN anywhere", expr->src.varref.used_name->text);
            msg_report();
        }
    }
}
