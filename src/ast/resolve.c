#include <ast/resolve.h>
#include <ast/init.h>
#include <ast/prog.h>
#include <ast/types.h>
#include <common.h>
#include <runtime.h>
#include <assert.h>
#include <stddef.h>


// Resolve a line number that 'expr' refers to
static void resolve_lineno(ast_expr* expr)
{
    ast_line* target = ast_find_line(expr->src.lineno);
    expr->analysis.target = target;
    if (target) {
        ++target->analysis.references;
    } else {
        location loc = { ast_prog_file(), expr->line->lineno };
        msg_begin(msg_class_warning, &loc);
        msg_prog_line(expr->line->source, expr->source_pos);
        msg_print("Line $L does not exist", expr->src.lineno);
        msg_report();
    }
}


// Resolve the line numbers that a statement jumps to. The line numbers of
// LIST are a range, not lines that must exist
static void resolve_stmt(ast_stmt* stmt)
{
    if (stmt->tag == s_LIST) {
        return;
    }
    for (size_t i = 0; i < stmt->param.count; ++i) {
        ast_expr* expr = stmt->param.elements[i];
        if (expr->tag == e_lineno) {
            resolve_lineno(expr);
        }
    }
}


// Resolve all line numbers in ast.current
void resolve_lines(void)
{
    ast_prog* prog = ast.current;
    assert(prog);
    for (size_t i = 0; i < prog->lines.size; ++i) {
        ast_line* line = prog->lines.array[i];
        line->analysis.owner = prog;
        line->analysis.index = i;
        line->analysis.references = 0;
    }
    ast_visit_stmts(resolve_stmt);
}


// Add the items of a DATA statement to the list of ast.current
static void collect_stmt(ast_stmt* stmt)
{
    if (stmt->tag != s_DATA) {
        return;
    }
    ast_data_ref_array* data = &ast.current->analysis.data;
    const ast_data_list* items = &stmt->src.data;
    for (size_t i = 0; i < items->count; ++i) {
        if (data->count == data->cap) {
            size_t cap = data->cap == 0 ? 64 : data->cap * 2;
            data->refs = (ast_data_ref*)xrealloc(data->refs, alloc_mul(cap, sizeof(ast_data_ref)));
            data->cap = cap;
        }
        ast_data_ref* ref = &data->refs[data->count++];
        ref->item = &items->items[i];
        ref->line = stmt->line;
    }
}


// Collect the DATA items of ast.current
void collect_data(void)
{
    assert(ast.current);
    ast.current->analysis.data.count = 0;
    ast_visit_stmts(collect_stmt);
}
