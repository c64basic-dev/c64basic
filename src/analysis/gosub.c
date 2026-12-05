#include <analysis/gosub.h>
#include <ast.h>
#include <common.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>


// What warn_gosubs() works with: for each block the last search that came to
// it, so the marks need not be cleared, and the blocks still to look at
typedef struct {
    size_t*             seen;       // 1 + the search that saw it, 0 if none
    const ast_basic_block** todo;
    size_t              search;
} gosub_search;


// Whether an edge of 'kind' is followed from a subroutine: not RUN, which
// empties the stack, and not RETURN, which leaves the subroutine
static bool followed(edge_kind kind)
{
    return kind != edge_run && kind != edge_return;
}


// Whether 'goal' can be reached from 'from' along followed edges; a nested
// GOSUB is followed both into its subroutine and on after it
static bool reaches(gosub_search* s, const ast_basic_block* from, const ast_basic_block* goal)
{
    ++s->search;
    size_t count = 0;
    s->seen[from->index] = s->search;
    s->todo[count++] = from;
    while (count > 0) {
        const ast_basic_block* block = s->todo[--count];
        if (block == goal) {
            return true;
        }
        for (size_t e = 0; e < block->edge_count; ++e) {
            const ast_edge* edge = &block->edges[e];
            const ast_basic_block* target = edge->target;
            if (target && followed(edge->kind) && s->seen[target->index] != s->search) {
                s->seen[target->index] = s->search;
                s->todo[count++] = target;
            }
        }
    }
    return false;
}


// Warn that 'stmt', a GOSUB or ON ... GOSUB of 'prog', can be got back to
// from its subroutine at 'target' without RETURN
static void warn_gosub(const ast_prog* prog, const ast_stmt* stmt, const ast_basic_block* target)
{
    location loc = { ast_prog_file(prog), stmt->line->lineno };
    msg_begin(msg_class_warning, &loc);
    msg_prog_line(stmt->line->source, stmt->source_pos);
    msg_print("The subroutine in line $L can get back to this GOSUB without RETURN, so "
              "the stack of GOSUB grows", target->stmts[0]->line->lineno);
    msg_report();
}


void warn_gosubs(const ast_prog* prog)
{
    const ast_cfg* cfg = &prog->analysis.cfg;
    gosub_search s;
    s.seen = xcalloc_array(size_t, cfg->count + 1);
    s.todo = xmalloc_array(const ast_basic_block*, cfg->count + 1);
    s.search = 0;
    for (size_t n = 0; n < cfg->count; ++n) {
        const ast_basic_block* block = cfg->blocks[n];
        const ast_stmt* last = block->stmts[block->count - 1];
        if (last->tag != s_GOSUB && last->tag != s_ON_GOSUB) {
            continue;
        }
        for (size_t e = 0; e < block->edge_count; ++e) {
            const ast_edge* edge = &block->edges[e];
            if (edge->kind == edge_call && edge->target && reaches(&s, edge->target, block)) {
                warn_gosub(prog, last, edge->target);
                break;
            }
        }
    }
    xfree((void*)s.todo);
    xfree(s.seen);
}
