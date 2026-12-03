#include <ast/resolve.h>
#include <ast/init.h>
#include <ast/prog.h>
#include <ast/types.h>
#include <common.h>
#include <runtime.h>
#include <assert.h>
#include <stddef.h>


// Resolve a line number in 'prog' that 'expr' refers to
static void resolve_lineno(const ast_prog* prog, ast_expr* expr)
{
    ast_line* target = ast_find_line(prog, expr->src.lineno);
    expr->analysis.target = target;
    if (target) {
        ++target->analysis.references;
    } else {
        location loc = { ast_prog_file(prog), expr->line->lineno };
        msg_begin(msg_class_warning, &loc);
        msg_prog_line(expr->line->source, expr->source_pos);
        msg_print("Line $L does not exist", expr->src.lineno);
        msg_report();
    }
}


// Resolve the line numbers that a statement jumps to. The line numbers of
// LIST are a range, not lines that must exist
static void resolve_stmt(void* user, ast_stmt* stmt)
{
    const ast_prog* prog = (const ast_prog*)user;
    if (stmt->tag == s_LIST) {
        return;
    }
    for (size_t i = 0; i < stmt->param.count; ++i) {
        ast_expr* expr = stmt->param.items[i];
        if (expr->tag == e_lineno) {
            resolve_lineno(prog, expr);
        }
    }
}


// Resolve all line numbers in 'prog'
void resolve_lines(ast_prog* prog)
{
    for (size_t i = 0; i < prog->lines.count; ++i) {
        ast_line* line = prog->lines.items[i];
        line->analysis.owner = prog;
        line->analysis.index = i;
        line->analysis.references = 0;
    }
    ast_visit_stmts(prog, resolve_stmt, prog);
}


// Add the items of a DATA statement to the list of 'prog'
static void collect_stmt(void* user, ast_stmt* stmt)
{
    ast_prog* prog = (ast_prog*)user;
    if (stmt->tag != s_DATA) {
        return;
    }
    ast_data_ref_array* data = &prog->analysis.data;
    const ast_data_list* items = &stmt->src.data;
    for (size_t i = 0; i < items->count; ++i) {
        if (data->count == data->cap) {
            size_t cap = data->cap == 0 ? 64 : data->cap * 2;
            data->items = (ast_data_ref*)xrealloc(data->items, alloc_mul(cap, sizeof(ast_data_ref)));
            data->cap = cap;
        }
        ast_data_ref* ref = &data->items[data->count++];
        ref->item = &items->items[i];
        ref->line = stmt->line;
    }
}


// Collect the DATA items of 'prog'
void collect_data(ast_prog* prog)
{
    prog->analysis.data.count = 0;
    ast_visit_stmts(prog, collect_stmt, prog);
}
