#include <analysis/check.h>
#include <analysis/init.h>
#include <ast.h>
#include <common.h>
#include <runtime.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>


// What is being checked
typedef struct {
    const ast_prog*     prog;
    const ast_line*     line;       // NULL if none
    size_t*             counts;     // Counted for each symbol, in analysis.check,
                                    // so it is not lost if the check stops
                                    // with longjmp()
} checker;


// Report a bad tree at 'pos' in the line being checked, if any, and stop
NORETURN static void bad(const checker* c, size_t pos, const char* format, ...)
{
    const ast_line* line = c->line;
    const char* file = c->prog->open_path ? c->prog->open_path->text.str : NULL;
    location loc = { file, line ? line->lineno : NO_LINE_NUMBER };
    msg_begin(msg_class_error, loc.line != NO_LINE_NUMBER ? &loc : NULL);
    if (line) {
        size_t len = strlen(line->source);
        msg_prog_line(line->source, pos <= len ? pos : len);
    }
    msg_print("Bad syntax tree: ");
    va_list va;
    va_start(va, format);
    msg_vprint(format, va);
    va_end(va);
    msg_report();
    die();
}


// A zeroed array of 'size' counts, kept in analysis.check
static size_t* zeroed_counts(size_t size)
{
    if (analysis.check.cap < size) {
        xfree(analysis.check.counts);
        analysis.check.counts = xcalloc_array(size_t, size);
        analysis.check.cap = size;
    }
    if (size > 0) {
        memset(analysis.check.counts, 0, size * sizeof(size_t));
    }
    return analysis.check.counts;
}


// Check the symbol of 'expr' and its sub-expressions, and count their uses.
// 'definition' is set for the head of DEF FN
static void check_expr_symbols(checker* c, const ast_expr* expr, bool definition)
{
    const ast_symbol_table* symbols = &c->prog->analysis.symbols;
    if (expr->tag == e_varref || expr->tag == e_FN) {
        const ast_symbol* symbol = expr->analysis.symbol;
        if (!symbol || symtab_find(&symbols->table, expr->src.varref.key) != symbol) {
            bad(c, expr->source_pos, "$R does not have its own symbol",
                expr->src.varref.used_name->text);
        }
        ++c->counts[symbol->index];
        if (definition) {
            ++c->counts[symbols->count + symbol->index];
        }
    }
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        check_expr_symbols(c, expr->arguments.elements[i], false);
    }
}


// Check the symbols in a list of statements, and count their uses
static void check_list_symbols(checker* c, const ast_stmt_list* list)
{
    for (const ast_stmt* stmt = list->first; stmt; stmt = stmt->next) {
        for (size_t i = 0; i < stmt->param.count; ++i) {
            check_expr_symbols(c, stmt->param.elements[i], stmt->tag == s_DEF && i == 0);
        }
        if (stmt->tag == s_IF) {
            check_list_symbols(c, &stmt->src.body);
        }
    }
}


// Check what resolve_variables() found in c->program
static void check_symbols(checker* c)
{
    const ast_prog* prog = c->prog;
    const ast_symbol_table* symbols = &prog->analysis.symbols;
    size_t count = 0;
    const ast_symbol* last = NULL;
    c->line = NULL;
    for (const ast_symbol* symbol = symbols->first; symbol; symbol = symbol->next) {
        c->line = symbol->first_use->line;
        if (symbol->index != count || symtab_find(&symbols->table, symbol->key) != symbol
            || symbol->first_use->analysis.symbol != symbol) {
            bad(c, symbol->first_use->source_pos, "the symbol $R is not number $N of the list",
                symbol->key->text, count);
        }
        last = symbol;
        if (++count > symbols->count) {
            break;
        }
    }
    if (count != symbols->count || last != symbols->last
        || symtab_count(&symbols->table) != symbols->count) {
        bad(c, 0, "the program says it has $N symbols, but has $N", symbols->count, count);
    }

    c->counts = zeroed_counts(2 * count);
    for (size_t i = 0; i < prog->lines.size; ++i) {
        c->line = prog->lines.array[i];
        check_list_symbols(c, &c->line->stmts);
    }
    for (const ast_symbol* symbol = symbols->first; symbol; symbol = symbol->next) {
        const ast_expr* first = symbol->first_use;
        c->line = first->line;
        size_t uses = c->counts[symbol->index];
        size_t definitions = c->counts[count + symbol->index];
        if (symbol->uses != uses || symbol->definitions != definitions) {
            bad(c, first->source_pos, "$R is used $N times and defined $N, but says $N and $N",
                symbol->key->text, uses, definitions, symbol->uses, symbol->definitions);
        }
        if (symbol->dimensions != first->arguments.count) {
            bad(c, first->source_pos, "$R has $N indices at its first use, but says $N",
                symbol->key->text, first->arguments.count, symbol->dimensions);
        }
    }
}


// Check 'prog' and the results of all analysis of it
void analysis_check_prog(const ast_prog* prog)
{
    ast_check_prog(prog, true);
    checker c = { prog, NULL, NULL };
    if (!prog->analysis.symbols.resolved) {
        bad(&c, 0, "resolve_variables() has not been run");
    }
    check_symbols(&c);
}
