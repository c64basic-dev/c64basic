#include <analysis/stack.h>
#include <ast.h>
#include <common.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>


// The most stacks kept for a block, and the most frames on one. Beyond
// them, the stack there is not known
#define MAX_STACKS  16
#define MAX_DEPTH   32


// A stack of FOR and GOSUB: each frame is the index of the block that the
// FOR or GOSUB ends, bottom first
typedef struct {
    size_t  depth;
    size_t  frames[MAX_DEPTH];
} stack;


// The stacks that may be at a place: 'top' if it is not known
typedef struct {
    bool    reached;
    bool    top;
    size_t  count;
    stack   stacks[MAX_STACKS];
} stack_set;


// That the FOR or GOSUB of block 'needs' can only be static if the FOR of
// block 'above' is, as it, or NEXT or RETURN of it, removes that from above
// itself
typedef struct {
    size_t  needs;
    size_t  above;
} constraint;


// The whole analysis
typedef struct {
    ast_prog*       prog;
    const ast_cfg*  cfg;
    stack_set*      in;         // At the start of each block
    bool*           dirty;
    bool            collecting; // The last pass, which writes the results
    bool            any_top;    // In collecting: a stack is not known
    bool*           dynamic;    // In collecting: FOR that are not static
    constraint*     constraints;
    size_t          constraint_count;
    size_t          constraint_cap;
    stack_set       work;
    stack_set       next;
} analyser;


//-----------------------------------------------------------------------------
//  Frames and stacks
//-----------------------------------------------------------------------------

static const ast_stmt* last_of(const analyser* a, size_t block)
{
    const ast_basic_block* b = a->cfg->blocks[block];
    return b->stmts[b->count - 1];
}


static bool is_for(const analyser* a, size_t frame)
{
    return last_of(a, frame)->tag == s_FOR;
}


static const ast_symbol* var_of(const analyser* a, size_t frame)
{
    return last_of(a, frame)->param.items[0]->analysis.symbol;
}


// The block where a FOR or GOSUB in 'block' goes on: after FOR, the loop,
// along its edge_fall; after GOSUB, along its edge_resume. NULL if none, at
// the end of the program
static const ast_basic_block* after_of(const analyser* a, size_t block, edge_kind kind)
{
    const ast_basic_block* b = a->cfg->blocks[block];
    for (size_t e = 0; e < b->edge_count; ++e) {
        if (b->edges[e].kind == kind) {
            return b->edges[e].target;
        }
    }
    return NULL;
}


// The frame in 's' that NEXT of 'var', or of the FOR on top if NULL,
// matches; SIZE_MAX if none, when it stops with an error
static size_t next_match(const analyser* a, const stack* s, const ast_symbol* var)
{
    for (size_t i = s->depth; i > 0 && is_for(a, s->frames[i - 1]); --i) {
        if (!var || var_of(a, s->frames[i - 1]) == var) {
            return i - 1;
        }
    }
    return SIZE_MAX;
}


// The frame of the GOSUB in 's' that RETURN goes back to, past the FOR
// above it; SIZE_MAX if none
static size_t return_match(const analyser* a, const stack* s)
{
    for (size_t i = s->depth; i > 0; --i) {
        if (!is_for(a, s->frames[i - 1])) {
            return i - 1;
        }
    }
    return SIZE_MAX;
}


static void clear_set(stack_set* set)
{
    set->reached = false;
    set->top = false;
    set->count = 0;
}


// 'set' may also have 's'. Returns whether it changed
static bool add_stack(stack_set* set, const stack* s)
{
    bool changed = !set->reached;
    set->reached = true;
    if (set->top) {
        return changed;
    }
    for (size_t i = 0; i < set->count; ++i) {
        const stack* t = &set->stacks[i];
        if (t->depth == s->depth && memcmp(t->frames, s->frames, s->depth * sizeof(size_t)) == 0) {
            return changed;
        }
    }
    if (set->count == MAX_STACKS) {
        set->top = true;
    } else {
        set->stacks[set->count++] = *s;
    }
    return true;
}


// The stack in 'set' is not known. Returns whether it changed
static bool add_top(stack_set* set)
{
    bool changed = !set->reached || !set->top;
    set->reached = true;
    set->top = true;
    return changed;
}


// 'from' may be at the start of the block 'k'
static void push_set(analyser* a, const ast_basic_block* k, const stack_set* from)
{
    if (!k || a->collecting || !from->reached) {
        return;
    }
    stack_set* in = &a->in[k->index];
    bool changed = false;
    if (from->top) {
        changed = add_top(in);
    } else {
        for (size_t i = 0; i < from->count; ++i) {
            changed = add_stack(in, &from->stacks[i]) || changed;
        }
    }
    if (changed) {
        a->dirty[k->index] = true;
    }
}


static void push_stack(analyser* a, const ast_basic_block* k, const stack* s)
{
    if (!k || a->collecting) {
        return;
    }
    if (add_stack(&a->in[k->index], s)) {
        a->dirty[k->index] = true;
    }
}


static void push_top(analyser* a, const ast_basic_block* k)
{
    if (!k || a->collecting) {
        return;
    }
    if (add_top(&a->in[k->index])) {
        a->dirty[k->index] = true;
    }
}


// 's' with 'frame' on top, into 'set', or the stack is not known if it
// gets too deep
static void add_pushed(stack_set* set, const stack* s, size_t frame)
{
    if (s->depth == MAX_DEPTH) {
        add_top(set);
        return;
    }
    stack t = *s;
    t.frames[t.depth++] = frame;
    add_stack(set, &t);
}


//-----------------------------------------------------------------------------
//  Results
//-----------------------------------------------------------------------------

// In collecting: a NEXT or FOR of 'var' (NULL for NEXT without one) that
// looks down 's' stops at the GOSUB of frame 'i', as on the C64. If that
// GOSUB had no frame at run time, it would look on below it, so where a FOR
// it would find is below, the GOSUB must keep its frame
static void check_blocked(analyser* a, const stack* s, size_t i, const ast_symbol* var)
{
    for (size_t j = 0; j < i; ++j) {
        if (is_for(a, s->frames[j]) && (!var || var_of(a, s->frames[j]) == var)) {
            a->dynamic[s->frames[i]] = true;
            return;
        }
    }
}


// The frame where a NEXT or FOR of 'var' (NULL for the FOR on top) that
// looks down 's' stops without finding it: the GOSUB below the FOR above
// it; SIZE_MAX if it reaches the bottom
static size_t blocked_at(const analyser* a, const stack* s, const ast_symbol* var)
{
    for (size_t i = s->depth; i > 0; --i) {
        if (!is_for(a, s->frames[i - 1])) {
            return i - 1;
        }
        if (!var) {
            return SIZE_MAX;
        }
    }
    return SIZE_MAX;
}


static void add_constraint(analyser* a, size_t needs, size_t above)
{
    if (a->constraint_count == a->constraint_cap) {
        a->constraint_cap = a->constraint_cap ? a->constraint_cap * 2 : 32;
        a->constraints = (constraint*)xrealloc(a->constraints,
                                               alloc_mul(a->constraint_cap, sizeof(constraint)));
    }
    a->constraints[a->constraint_count].needs = needs;
    a->constraints[a->constraint_count].above = above;
    ++a->constraint_count;
}


// What is being found for 'matches': the frames, one each
typedef struct {
    bool    known;
    bool    may_fail;
    size_t  count;
    size_t  frames[MAX_STACKS];
} found;


static void begin_found(found* f)
{
    f->known = true;
    f->may_fail = false;
    f->count = 0;
}


static void add_found(found* f, size_t frame)
{
    for (size_t i = 0; i < f->count; ++i) {
        if (f->frames[i] == frame) {
            return;
        }
    }
    // There are no more frames than stacks, as each gives one
    f->frames[f->count++] = frame;
}


// Write 'f' into 'm', in the region of the control flow graph
static void write_found(analyser* a, ast_matches* m, const found* f)
{
    m->known = f->known;
    m->may_fail = f->may_fail;
    m->count = f->known ? f->count : 0;
    m->stmts = region_array(&a->prog->analysis.cfg.region, const ast_stmt*, m->count + 1);
    for (size_t i = 0; i < m->count; ++i) {
        m->stmts[i] = last_of(a, f->frames[i]);
    }
}


//-----------------------------------------------------------------------------
//  Blocks
//-----------------------------------------------------------------------------

// FOR in the block 'k', with the stacks 'w'
static void run_for(analyser* a, size_t k, const stack_set* w)
{
    const ast_basic_block* loop = after_of(a, k, edge_fall);
    if (a->collecting && !loop) {
        a->dynamic[k] = true;   // NEXT would go on at the end of the program
    }
    if (w->top) {
        push_top(a, loop);
        return;
    }
    const ast_symbol* var = var_of(a, k);
    for (size_t i = 0; i < w->count; ++i) {
        stack s = w->stacks[i];
        // A FOR of the variable is removed, with those above it, as NEXT
        // finds it
        size_t found = next_match(a, &s, var);
        if (found != SIZE_MAX) {
            if (a->collecting) {
                for (size_t j = found + 1; j < s.depth; ++j) {
                    add_constraint(a, k, s.frames[j]);
                }
            }
            s.depth = found;
        } else if (a->collecting) {
            size_t at = blocked_at(a, &s, var);
            if (at != SIZE_MAX) {
                check_blocked(a, &s, at, var);
            }
        }
        if (a->collecting) {
            // Below a GOSUB, it is on the stack twice
            for (size_t j = 0; j < s.depth; ++j) {
                if (s.frames[j] == k) {
                    a->dynamic[k] = true;
                }
            }
        }
        if (s.depth == MAX_DEPTH) {
            push_top(a, loop);
        } else {
            s.frames[s.depth++] = k;
            push_stack(a, loop, &s);
        }
    }
}


// NEXT 'stmt' at the end of the block 'k', with the stacks 'w'
static void run_next(analyser* a, size_t k, const ast_stmt* stmt, stack_set* w)
{
    size_t vars = stmt->param.count;
    size_t positions = vars > 0 ? vars : 1;
    ast_matches* matches = NULL;
    if (a->collecting) {
        matches = region_array(&a->prog->analysis.cfg.region, ast_matches, positions);
        for (size_t v = 0; v < positions; ++v) {
            found none;
            begin_found(&none);
            none.may_fail = true;
            write_found(a, &matches[v], &none);
        }
        ((ast_stmt*)stmt)->analysis.matches = matches;
    }
    for (size_t v = 0; v < positions && w->reached; ++v) {
        const ast_symbol* var = vars > 0 ? stmt->param.items[v]->analysis.symbol : NULL;
        found f;
        begin_found(&f);
        if (w->top) {
            // Any FOR of the variable may go on
            f.known = false;
            for (size_t b = 0; b < a->cfg->count; ++b) {
                if (is_for(a, b) && (!var || var_of(a, b) == var)) {
                    push_top(a, after_of(a, b, edge_fall));
                }
            }
        } else {
            stack_set* done = &a->next;
            clear_set(done);
            for (size_t i = 0; i < w->count; ++i) {
                const stack* s = &w->stacks[i];
                size_t m = next_match(a, s, var);
                if (m == SIZE_MAX) {
                    f.may_fail = true;
                    size_t at = a->collecting ? blocked_at(a, s, var) : SIZE_MAX;
                    if (at != SIZE_MAX) {
                        check_blocked(a, s, at, var);
                    }
                    continue;
                }
                size_t frame = s->frames[m];
                add_found(&f, frame);
                if (a->collecting) {
                    for (size_t j = m + 1; j < s->depth; ++j) {
                        add_constraint(a, frame, s->frames[j]);
                    }
                }
                stack t = *s;
                t.depth = m + 1;
                push_stack(a, after_of(a, frame, edge_fall), &t);
                t.depth = m;
                add_stack(done, &t);
            }
            *w = *done;
        }
        if (a->collecting) {
            write_found(a, &matches[v], &f);
            if (!f.known || f.count > 1 || f.may_fail) {
                for (size_t i = 0; i < f.count; ++i) {
                    a->dynamic[f.frames[i]] = true;
                }
            }
        }
    }
    const ast_basic_block* block = a->cfg->blocks[k];
    for (size_t e = 0; e < block->edge_count; ++e) {
        if (block->edges[e].kind == edge_done) {
            push_set(a, block->edges[e].target, w);
        }
    }
}


// RETURN 'stmt' at the end of a block, with the stacks 'w'
static void run_return(analyser* a, const ast_stmt* stmt, const stack_set* w)
{
    found f;
    begin_found(&f);
    if (w->top) {
        f.known = false;
        for (size_t b = 0; b < a->cfg->count; ++b) {
            stmt_tag tag = last_of(a, b)->tag;
            if (tag == s_GOSUB || tag == s_ON_GOSUB) {
                push_top(a, after_of(a, b, edge_resume));
            }
        }
    } else {
        for (size_t i = 0; i < w->count; ++i) {
            const stack* s = &w->stacks[i];
            size_t m = return_match(a, s);
            if (m == SIZE_MAX) {
                f.may_fail = true;
                continue;
            }
            add_found(&f, s->frames[m]);
            if (a->collecting) {
                // RETURN removes the FOR above the GOSUB
                for (size_t j = m + 1; j < s->depth; ++j) {
                    add_constraint(a, s->frames[m], s->frames[j]);
                }
            }
            stack t = *s;
            t.depth = m;
            push_stack(a, after_of(a, s->frames[m], edge_resume), &t);
        }
    }
    if (a->collecting) {
        ast_matches* m = region_array(&a->prog->analysis.cfg.region, ast_matches, 1);
        write_found(a, m, &f);
        ((ast_stmt*)stmt)->analysis.matches = m;
        if (!f.known || f.count > 1 || f.may_fail) {
            for (size_t i = 0; i < f.count; ++i) {
                a->dynamic[f.frames[i]] = true;
            }
        }
    }
}


// The block 'k', from the stacks at its start
static void run_block(analyser* a, size_t k)
{
    const ast_basic_block* block = a->cfg->blocks[k];
    stack_set* w = &a->work;
    *w = a->in[k];
    if (!w->reached) {
        return;
    }
    stack empty;
    empty.depth = 0;
    for (size_t i = 0; i < block->count; ++i) {
        if (block->stmts[i]->tag == s_CLR) {
            clear_set(w);
            add_stack(w, &empty);
        }
    }
    if (a->collecting && w->top) {
        a->any_top = true;
    }
    const ast_stmt* last = block->stmts[block->count - 1];
    switch (last->tag) {
        case s_FOR:
            run_for(a, k, w);
            break;
        case s_NEXT:
            run_next(a, k, last, w);
            break;
        case s_GOSUB:
        case s_ON_GOSUB:
            for (size_t e = 0; e < block->edge_count; ++e) {
                const ast_edge* edge = &block->edges[e];
                if (edge->kind == edge_call && edge->target) {
                    if (w->top) {
                        push_top(a, edge->target);
                        continue;
                    }
                    stack_set* called = &a->next;
                    clear_set(called);
                    for (size_t i = 0; i < w->count; ++i) {
                        add_pushed(called, &w->stacks[i], k);
                        for (size_t j = 0; a->collecting && j < w->stacks[i].depth; ++j) {
                            if (w->stacks[i].frames[j] == k) {
                                a->dynamic[k] = true;   // It calls itself
                            }
                        }
                    }
                    if (a->collecting && last->tag == s_ON_GOSUB) {
                        a->dynamic[k] = true;
                    }
                    push_set(a, edge->target, called);
                } else if (edge->kind == edge_resume && last->tag == s_ON_GOSUB) {
                    // When the number is not among its lines
                    push_set(a, edge->target, w);
                }
            }
            break;
        case s_RETURN:
            run_return(a, last, w);
            break;
        case s_RUN: {
            stack_set* cleared = &a->next;
            clear_set(cleared);
            add_stack(cleared, &empty);
            for (size_t e = 0; e < block->edge_count; ++e) {
                push_set(a, block->edges[e].target, cleared);
            }
            break;
        }
        default:
            for (size_t e = 0; e < block->edge_count; ++e) {
                push_set(a, block->edges[e].target, w);
            }
            break;
    }
}


//-----------------------------------------------------------------------------
//  The analysis
//-----------------------------------------------------------------------------

// Which FOR are static, from what the last pass found: a FOR that depends
// on one that is not, and every FOR of a variable of which one is not, are
// not either, until nothing changes
static void find_static(analyser* a)
{
    size_t count = a->cfg->count;
    bool changed;
    do {
        changed = false;
        for (size_t i = 0; i < a->constraint_count; ++i) {
            const constraint* c = &a->constraints[i];
            if (a->dynamic[c->above] && !a->dynamic[c->needs]) {
                a->dynamic[c->needs] = true;
                changed = true;
            }
        }
        for (size_t k = 0; k < count; ++k) {
            if (!is_for(a, k) || !a->in[k].reached || !a->dynamic[k]) {
                continue;
            }
            for (size_t j = 0; j < count; ++j) {
                if (is_for(a, j) && a->in[j].reached && !a->dynamic[j]
                        && var_of(a, j) == var_of(a, k)) {
                    a->dynamic[j] = true;
                    changed = true;
                }
            }
        }
    } while (changed);
    for (size_t k = 0; k < count; ++k) {
        stmt_tag tag = last_of(a, k)->tag;
        if (tag == s_FOR || tag == s_GOSUB) {
            ((ast_stmt*)last_of(a, k))->analysis.static_frame
                = a->in[k].reached && !a->dynamic[k] && !a->any_top;
        }
    }
}


void analyse_stack(ast_prog* prog)
{
    analyser a;
    memset(&a, 0, sizeof a);
    a.prog = prog;
    a.cfg = &prog->analysis.cfg;
    size_t count = a.cfg->count;
    for (size_t k = 0; k < count; ++k) {
        const ast_basic_block* block = a.cfg->blocks[k];
        for (size_t i = 0; i < block->count; ++i) {
            block->stmts[i]->analysis.matches = NULL;
            block->stmts[i]->analysis.static_frame = false;
        }
    }
    if (count == 0) {
        return;
    }
    a.in = xmalloc_array(stack_set, count);
    a.dirty = xcalloc_array(bool, count);
    a.dynamic = xcalloc_array(bool, count);
    for (size_t k = 0; k < count; ++k) {
        clear_set(&a.in[k]);
    }

    // The program starts with an empty stack
    stack empty;
    empty.depth = 0;
    push_stack(&a, a.cfg->blocks[0], &empty);
    bool any;
    do {
        any = false;
        for (size_t k = 0; k < count; ++k) {
            if (a.dirty[k]) {
                a.dirty[k] = false;
                any = true;
                run_block(&a, k);
            }
        }
    } while (any);

    a.collecting = true;
    for (size_t k = 0; k < count; ++k) {
        run_block(&a, k);
    }
    find_static(&a);

    xfree(a.constraints);
    xfree(a.dynamic);
    xfree(a.dirty);
    xfree(a.in);
}
