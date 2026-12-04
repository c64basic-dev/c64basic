#include <analysis/cfg.h>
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
    location loc = { ast_prog_file(c->prog), line ? line->lineno : NO_LINE_NUMBER };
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


// Check the symbol of a node of an expression, if it is a variable or FN, and
// count the use; 'user' is the checker
static void check_expr_symbol(void* user, ast_expr* expr)
{
    checker* c = (checker*)user;
    const ast_symbol_table* symbols = &c->prog->analysis.symbols;
    if (expr->tag == e_varref || expr->tag == e_FN) {
        const ast_symbol* symbol = expr->analysis.symbol;
        if (!symbol || symtab_find(&symbols->table, expr->src.varref.key) != symbol) {
            bad(c, expr->source_pos, "$R does not have its own symbol",
                expr->src.varref.used_name->text);
        }
        ++c->counts[symbol->index];
    }
}


// Check the symbols in the parameters of a statement, and count their uses;
// the head of DEF FN also counts as a definition, and an array in DIM as a
// DIM, where the first must be the one its symbol has. 'user' is the checker
static void check_stmt_symbols(void* user, ast_stmt* stmt)
{
    checker* c = (checker*)user;
    size_t count = c->prog->analysis.symbols.count;
    c->line = stmt->line;
    for (size_t i = 0; i < stmt->param.count; ++i) {
        ast_visit_expr(stmt->param.items[i], check_expr_symbol, NULL, c);
    }
    if (stmt->tag == s_DEF) {
        const ast_symbol* symbol = stmt->param.items[0]->analysis.symbol;
        ++c->counts[count + symbol->index];
    }
    if (stmt->tag == s_DIM) {
        for (size_t i = 0; i < stmt->param.count; ++i) {
            const ast_expr* array = stmt->param.items[i];
            const ast_symbol* symbol = array->analysis.symbol;
            if (ast_is_array(symbol->type) && c->counts[2 * count + symbol->index]++ == 0
                && symbol->dim != array) {
                bad(c, array->source_pos, "the first DIM of $R is here, but its symbol says "
                    "otherwise", symbol->key->text);
            }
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
        if (!symbol->first_use) {
            c->line = NULL;
            bad(c, 0, "the symbol $R has no first use", symbol->key->text);
        }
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

    c->counts = zeroed_counts(3 * count);
    ast_visit_stmts(prog, check_stmt_symbols, c);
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
        if (symbol->dim && c->counts[2 * count + symbol->index] == 0) {
            bad(c, first->source_pos, "$R is in no DIM, but its symbol says it is",
                symbol->key->text);
        }
    }
}


// Whether a statement with 'tag' can only go on to the next statement, so it
// can be anywhere in a block, not only last
static bool only_goes_on(stmt_tag tag)
{
    switch (tag) {
        case s_GOTO:
        case s_GOSUB:
        case s_ON_GOTO:
        case s_ON_GOSUB:
        case s_IF:
        case s_FOR:
        case s_NEXT:
        case s_RETURN:
        case s_RUN:
        case s_END:
        case s_STOP:
        case s_NEW:
        case s_LIST:
        case s_CONT:
        case s_LOAD:
        case s_fatal:
            return false;
        default:
            return true;
    }
}


// Whether an edge of 'kind' may have no target
static bool may_have_no_target(edge_kind kind)
{
    return kind == edge_loop || kind == edge_return || kind == edge_exit || kind == edge_error;
}


// What check_cfg() has come to, as it walks the statements in program order
typedef struct {
    checker*                c;
    const ast_cfg*          cfg;
    size_t                  block;  // Index of the block of the next statement
    size_t                  stmt;   // Its index in the block
    const ast_stmt*         last;   // The statement before it, NULL if none
} cfg_walk;


// Check that 'stmt', the next statement in program order, is the next in
// the blocks, and knows its block. 'user' is the cfg_walk
static void check_cfg_stmt(void* user, ast_stmt* stmt)
{
    cfg_walk* w = (cfg_walk*)user;
    checker* c = w->c;
    c->line = stmt->line;
    if (w->block == w->cfg->count) {
        bad(c, stmt->source_pos, "the statement is in no basic block");
    }
    const ast_basic_block* block = w->cfg->blocks[w->block];
    if (block->stmts[w->stmt] != stmt) {
        bad(c, stmt->source_pos, "the statement is not number $N of block B$N, as program "
            "order says", w->stmt, w->block);
    }
    if (stmt->analysis.block != block) {
        bad(c, stmt->source_pos, "the statement is in block B$N, but says otherwise", w->block);
    }
    if (w->stmt + 1 < block->count && !only_goes_on(stmt->tag)) {
        bad(c, stmt->source_pos, "$Z is not last in block B$N", ast_stmt_name(stmt->tag),
            w->block);
    }
    const ast_stmt* before = w->stmt == 0 ? w->last : NULL;
    bool return_point = before && (before->tag == s_FOR || before->tag == s_GOSUB
                                   || before->tag == s_ON_GOSUB);
    if (w->stmt == 0 && block->return_point_of != (return_point ? before : NULL)) {
        bad(c, stmt->source_pos, "block B$N does not have the return point it should",
            w->block);
    }
    if (w->stmt > 0 && (w->last->tag == s_FOR || w->last->tag == s_GOSUB
                        || w->last->tag == s_ON_GOSUB)) {
        bad(c, stmt->source_pos, "a block must begin after $Z", ast_stmt_name(w->last->tag));
    }
    w->last = stmt;
    if (++w->stmt == block->count) {
        ++w->block;
        w->stmt = 0;
    }
}


// Check the blocks of a program and their edges
static void check_cfg(checker* c)
{
    const ast_cfg* cfg = &c->prog->analysis.cfg;
    c->line = NULL;
    if (!cfg->built) {
        bad(c, 0, "build_cfg() has not been run");
    }
    c->counts = zeroed_counts(cfg->count);
    for (size_t n = 0; n < cfg->count; ++n) {
        const ast_basic_block* block = cfg->blocks[n];
        if (!block || block->index != n || block->count == 0 || block->edge_count == 0) {
            bad(c, 0, "block B$N is not right", n);
        }
        c->line = block->stmts[0]->line;
        size_t pos = block->stmts[0]->source_pos;
        for (size_t e = 0; e < block->edge_count; ++e) {
            const ast_edge* edge = &block->edges[e];
            const ast_basic_block* target = edge->target;
            if (edge->kind <= edge_undefined || edge->kind >= edge_end_of_values) {
                bad(c, pos, "block B$N has an edge of the bad kind $I", n, (integer)edge->kind);
            }
            if (!target) {
                if (!may_have_no_target(edge->kind)) {
                    bad(c, pos, "edge $Z of block B$N has no target", edge_name(edge->kind), n);
                }
                continue;
            }
            if (target->index >= cfg->count || cfg->blocks[target->index] != target) {
                bad(c, pos, "edge $Z of block B$N goes to a block of another program",
                    edge_name(edge->kind), n);
            }
            if (edge->kind == edge_exit || edge->kind == edge_error) {
                bad(c, pos, "edge $Z of block B$N has a target", edge_name(edge->kind), n);
            }
            bool to_line = edge->kind == edge_goto || edge->kind == edge_call
                           || edge->kind == edge_run || edge->kind == edge_false;
            const ast_stmt* first = target->stmts[0];
            if (to_line && first != first->line->stmts.first) {
                bad(c, pos, "edge $Z of block B$N does not go to the beginning of a line",
                    edge_name(edge->kind), n);
            }
            if (edge->kind == edge_cont && target->index != n) {
                bad(c, pos, "edge cont of block B$N does not go to the block itself", n);
            }
            bool to_next = edge->kind == edge_fall || edge->kind == edge_done
                           || edge->kind == edge_resume;
            if (to_next && target->index != n + 1) {
                bad(c, pos, "edge $Z of block B$N does not go to the next block",
                    edge_name(edge->kind), n);
            }
            ++c->counts[target->index];
        }
    }
    for (size_t n = 0; n < cfg->count; ++n) {
        const ast_basic_block* block = cfg->blocks[n];
        c->line = block->stmts[0]->line;
        if (block->predecessors != c->counts[n]) {
            bad(c, block->stmts[0]->source_pos, "block B$N has $N edges to it, but says $N",
                n, c->counts[n], block->predecessors);
        }
    }
    cfg_walk w = { c, cfg, 0, 0, NULL };
    ast_visit_stmts(c->prog, check_cfg_stmt, &w);
    if (w.block != cfg->count) {
        c->line = NULL;
        bad(c, 0, "the program has $N basic blocks, but $N are used", cfg->count, w.block);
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
    check_cfg(&c);
}
