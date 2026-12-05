#include <analysis/integers.h>
#include <ast.h>
#include <common.h>
#include <runtime.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>


// What is known about the values of a variable or an expression: 'whole' if
// they are all whole numbers, between 'lo' and 'hi', which are -HUGE_VAL and
// HUGE_VAL for no bound. Not whole is the top of the lattice: the values
// may be anything. A variable starts at [0, 0], as it is 0 before it is set
typedef struct {
    bool    whole;
    double  lo;
    double  hi;
} range;


// The largest whole number up to which all whole numbers are exact in a
// double; a bound beyond it is no bound
#define EXACT       9007199254740992.0  // 2^53

// How many times a bound of a variable may move before it is widened to no
// bound, so the analysis ends also for A=A+1 in a loop
#define WIDEN_AFTER 3


// A variable shared by the programs of the complex, by its key
typedef struct {
    range   value;
    int     lo_moves;   // How many times 'lo' and 'hi' have moved
    int     hi_moves;
} slot;


// A DEF FN: the function, the variable of its parameter, and its body
typedef struct {
    const ast_symbol*   fn;
    const ast_symbol*   param;
    const ast_expr*     body;
} def_fn;


// One program of the complex: for each of its symbols, by index, its slot,
// and its DEF FN
typedef struct {
    const ast_prog*     prog;
    size_t*             slot_of;
    def_fn*             defs;
    size_t              def_count;
    size_t              def_cap;
} program;


// The whole analysis
typedef struct {
    slot*       slots;
    size_t      slot_count;
    program*    programs;
    size_t      count;
    range       data;       // What READ into a numeric variable can give
    bool        changed;    // A slot changed in this round
    int         fn_depth;   // FN in FN, to stop at a function that calls itself
} analysis;


//-----------------------------------------------------------------------------
//  Ranges
//-----------------------------------------------------------------------------

static range not_whole(void)
{
    range r = { false, -HUGE_VAL, HUGE_VAL };
    return r;
}


// Whole numbers between 'lo' and 'hi', where a bound beyond EXACT is none
static range whole(double lo, double hi)
{
    range r = { true, lo < -EXACT ? -HUGE_VAL : lo, hi > EXACT ? HUGE_VAL : hi };
    return r;
}


static range any_whole(void)
{
    return whole(-HUGE_VAL, HUGE_VAL);
}


static range join(range a, range b)
{
    if (!a.whole || !b.whole) {
        return not_whole();
    }
    return whole(a.lo < b.lo ? a.lo : b.lo, a.hi > b.hi ? a.hi : b.hi);
}


// As an integer variable holds it: rounded down, so always whole
static range as_integer(range r)
{
    return r.whole ? r : any_whole();
}


// The product of two bounds, where 0 times no bound is 0
static double bound_mul(double a, double b)
{
    if (a == 0.0 || b == 0.0) {
        return 0.0;
    }
    return a * b;
}


static range add(range a, range b)
{
    if (!a.whole || !b.whole) {
        return not_whole();
    }
    return whole(a.lo + b.lo, a.hi + b.hi);
}


static range neg(range a)
{
    if (!a.whole) {
        return not_whole();
    }
    return whole(-a.hi, -a.lo);
}


static range mul(range a, range b)
{
    if (!a.whole || !b.whole) {
        return not_whole();
    }
    double p[4] = {
        bound_mul(a.lo, b.lo), bound_mul(a.lo, b.hi), bound_mul(a.hi, b.lo), bound_mul(a.hi, b.hi),
    };
    double lo = p[0];
    double hi = p[0];
    for (int i = 1; i < 4; ++i) {
        lo = p[i] < lo ? p[i] : lo;
        hi = p[i] > hi ? p[i] : hi;
    }
    return whole(lo, hi);
}


// AND and OR, which round down their operands to whole numbers first
static range logic(range a, range b, bool is_and)
{
    if (a.whole && b.whole && a.lo >= -1 && a.hi <= 0 && b.lo >= -1 && b.hi <= 0) {
        return whole(-1, 0);                // Of conditions, as is usual
    }
    if (a.whole && b.whole && a.lo >= 0 && b.lo >= 0 && a.hi < EXACT && b.hi < EXACT) {
        if (is_and) {
            return whole(0, a.hi < b.hi ? a.hi : b.hi);
        }
        double top = 1.0;
        double most = a.hi > b.hi ? a.hi : b.hi;
        while (top <= most) {
            top *= 2.0;
        }
        return whole(0, top - 1.0);
    }
    return any_whole();
}


//-----------------------------------------------------------------------------
//  Expressions
//-----------------------------------------------------------------------------

static range eval(analysis* a, const program* p, const ast_expr* expr);


// The slot of the variable of the e_varref 'expr' in 'p'
static slot* slot_of(analysis* a, const program* p, const ast_expr* expr)
{
    return &a->slots[p->slot_of[expr->analysis.symbol->index]];
}


// FN: what the bodies of its DEF FN in 'p' can give, with the parameter as
// its variable
static range eval_fn(analysis* a, const program* p, const ast_expr* expr)
{
    if (a->fn_depth > 8) {
        return not_whole();
    }
    ++a->fn_depth;
    bool any = false;
    range r = whole(0, 0);
    for (size_t i = 0; i < p->def_count; ++i) {
        if (p->defs[i].fn == expr->analysis.symbol) {
            range body = eval(a, p, p->defs[i].body);
            r = any ? join(r, body) : body;
            any = true;
        }
    }
    --a->fn_depth;
    // Without a DEF FN, FN stops the program, so it gives nothing
    return r;
}


static range eval(analysis* a, const program* p, const ast_expr* expr)
{
    const ast_expr* const* arg = (const ast_expr* const*)expr->arguments.items;
    switch (expr->tag) {
        case e_number: {
            const ast_known_int* known = &expr->known.number.int_val;
            return known->good ? whole((double)known->value, (double)known->value)
                               : not_whole();
        }
        case e_varref:
            return slot_of(a, p, expr)->value;
        case e_unary_plus:
            return eval(a, p, arg[0]);
        case e_unary_minus:
            return neg(eval(a, p, arg[0]));
        case e_add:
            return add(eval(a, p, arg[0]), eval(a, p, arg[1]));
        case e_sub:
            return add(eval(a, p, arg[0]), neg(eval(a, p, arg[1])));
        case e_mul:
            return mul(eval(a, p, arg[0]), eval(a, p, arg[1]));
        case e_NOT: {
            // NOT X is -X-1 of X rounded down
            range x = as_integer(eval(a, p, arg[0]));
            return add(neg(x), whole(-1, -1));
        }
        case e_AND:
        case e_OR:
            return logic(eval(a, p, arg[0]), eval(a, p, arg[1]), expr->tag == e_AND);
        case e_eq:
        case e_ne:
        case e_lt:
        case e_le:
        case e_gt:
        case e_ge:
            return whole(-1, 0);
        case e_always_true:
            return whole(-1, -1);
        case e_INT:
            return as_integer(eval(a, p, arg[0]));
        case e_ABS: {
            range x = eval(a, p, arg[0]);
            if (!x.whole) {
                return x;
            }
            double lo = x.lo >= 0 ? x.lo : x.hi <= 0 ? -x.hi : 0;
            double hi = -x.lo > x.hi ? -x.lo : x.hi;
            return whole(lo, hi);
        }
        case e_SGN:
            return whole(-1, 1);
        case e_LEN:
        case e_POS:
        case e_TI:
            return whole(0, HUGE_VAL);
        case e_ASC:
            return whole(0, MAX_CODEPOINT);
        case e_PEEK:
        case e_ST:
            return whole(0, 255);
        case e_FRE:
            return whole(536870912.0, 536870912.0);
        case e_FN:
            return eval_fn(a, p, expr);
        default:
            // The division, the power, and functions such as RND and VAL
            return not_whole();
    }
}


//-----------------------------------------------------------------------------
//  Statements
//-----------------------------------------------------------------------------

// The variable of 's' may also hold 'r': its range widens, to no bound for
// a bound that keeps moving
static void widen(analysis* a, slot* s, range r)
{
    range old = s->value;
    range now = join(old, r);
    if (now.whole && now.lo < old.lo && ++s->lo_moves > WIDEN_AFTER) {
        now.lo = -HUGE_VAL;
    }
    if (now.whole && now.hi > old.hi && ++s->hi_moves > WIDEN_AFTER) {
        now.hi = HUGE_VAL;
    }
    if (now.whole != old.whole || now.lo != old.lo || now.hi != old.hi) {
        s->value = now;
        a->changed = true;
    }
}


// A value 'r' is put into the variable of 'target', an e_varref
static void assign(analysis* a, const program* p, const ast_expr* target, range r)
{
    varref_type type = target->src.varref.type;
    if (type == v_integer || type == v_integer_array) {
        r = as_integer(r);
    }
    widen(a, slot_of(a, p, target), r);
}


// Calls of FN in 'expr' and below: the argument goes into the parameter of
// each DEF FN of the function in 'p'
static void walk_calls(analysis* a, const program* p, const ast_expr* expr)
{
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        walk_calls(a, p, expr->arguments.items[i]);
    }
    if (expr->tag != e_FN || expr->arguments.count == 0) {
        return;
    }
    range arg = eval(a, p, expr->arguments.items[0]);
    for (size_t i = 0; i < p->def_count; ++i) {
        if (p->defs[i].fn == expr->analysis.symbol) {
            widen(a, &a->slots[p->slot_of[p->defs[i].param->index]], arg);
        }
    }
}


// FOR var = start TO limit STEP step: the values of the variable, from the
// start to the last value that the loop gives it, which may pass the limit
// by one step
static range for_values(analysis* a, const program* p, const ast_stmt* stmt)
{
    const ast_expr* const* param = (const ast_expr* const*)stmt->param.items;
    range start = eval(a, p, param[1]);
    range limit = eval(a, p, param[2]);
    range step = stmt->param.count > 3 ? eval(a, p, param[3]) : whole(1, 1);
    if (!start.whole || !limit.whole || !step.whole) {
        return not_whole();
    }
    if (step.lo > 0) {
        return join(start, whole(start.lo, limit.hi + step.hi));
    }
    if (step.hi < 0) {
        return join(start, whole(limit.lo + step.lo, start.hi));
    }
    return any_whole();
}


// The statement 'stmt' of the program 'user' widens the variables it sets
static void visit_stmt(void* user, ast_stmt* stmt)
{
    analysis* a = (analysis*)((void**)user)[0];
    const program* p = (const program*)((void**)user)[1];
    for (size_t i = 0; i < stmt->param.count; ++i) {
        walk_calls(a, p, stmt->param.items[i]);
    }
    const ast_expr* const* param = (const ast_expr* const*)stmt->param.items;
    size_t count = stmt->param.count;
    switch (stmt->tag) {
        case s_LET:
            if (param[0]->result == r_number) {
                assign(a, p, param[0], eval(a, p, param[1]));
            }
            break;
        case s_FOR:
            assign(a, p, param[0], for_values(a, p, stmt));
            break;
        case s_READ:
            for (size_t i = 0; i < count; ++i) {
                if (param[i]->result == r_number) {
                    assign(a, p, param[i], a->data);
                }
            }
            break;
        case s_GET:
        case s_GET_hash:
            // A digit is its value, and other keys 0, or an error
            for (size_t i = stmt->tag == s_GET_hash ? 1 : 0; i < count; ++i) {
                if (param[i]->result == r_number) {
                    assign(a, p, param[i], whole(0, 9));
                }
            }
            break;
        case s_INPUT:
        case s_INPUT_hash:
            for (size_t i = stmt->tag == s_INPUT_hash ? 1 : 0; i < count; ++i) {
                if (param[i]->tag == e_varref && param[i]->result == r_number) {
                    assign(a, p, param[i], not_whole());
                }
            }
            break;
        default:
            break;
    }
}


// Add the DEF FN 'stmt' of the program 'user' to its list
static void collect_def(void* user, ast_stmt* stmt)
{
    program* p = (program*)user;
    if (stmt->tag != s_DEF) {
        return;
    }
    if (p->def_count == p->def_cap) {
        p->def_cap = p->def_cap ? p->def_cap * 2 : 4;
        p->defs = (def_fn*)xrealloc(p->defs, alloc_mul(p->def_cap, sizeof(def_fn)));
    }
    const ast_expr* fn = stmt->param.items[0];
    def_fn* def = &p->defs[p->def_count++];
    def->fn = fn->analysis.symbol;
    def->param = fn->arguments.items[0]->analysis.symbol;
    def->body = stmt->param.items[1];
}


//-----------------------------------------------------------------------------
//  Results
//-----------------------------------------------------------------------------

// 'r' as what is known about an integer
static ast_known_int known_of(range r)
{
    ast_known_int known;
    known.good = r.whole;
    known.min_value = r.whole && r.lo != -HUGE_VAL ? (integer)r.lo : INTEGER_MIN;
    known.max_value = r.whole && r.hi != HUGE_VAL ? (integer)r.hi : INTEGER_MAX;
    known.got_value = r.whole && r.lo == r.hi;
    known.value = known.got_value ? (integer)r.lo : 0;
    return known;
}


// Write what is known about each numeric expression in 'expr' and below
static void write_expr(analysis* a, const program* p, ast_expr* expr)
{
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        write_expr(a, p, expr->arguments.items[i]);
    }
    if (expr->result != r_number || expr->tag == e_number) {
        return;
    }
    expr->known.number.int_val = known_of(eval(a, p, expr));
}


// The statement 'stmt' of the program 'user': what is known about its
// expressions
static void write_stmt(void* user, ast_stmt* stmt)
{
    analysis* a = (analysis*)((void**)user)[0];
    const program* p = (const program*)((void**)user)[1];
    for (size_t i = 0; i < stmt->param.count; ++i) {
        write_expr(a, p, stmt->param.items[i]);
    }
}


static bool is_numeric(varref_type type)
{
    return type == v_float || type == v_integer || type == v_float_array
        || type == v_integer_array;
}


void analyse_integers(ast_prog* const* progs, size_t count)
{
    analysis a;
    a.slots = NULL;
    a.slot_count = 0;
    a.count = count;
    a.programs = xcalloc_array(program, count);
    a.changed = false;
    a.fn_depth = 0;

    // The slots, one for each key in all the programs
    symtab keys;
    symtab_init(&keys);
    size_t cap = 0;
    for (size_t k = 0; k < count; ++k) {
        program* p = &a.programs[k];
        p->prog = progs[k];
        const ast_symbol_table* symbols = &progs[k]->analysis.symbols;
        p->slot_of = xmalloc_array(size_t, symbols->count + 1);
        for (const ast_symbol* symbol = symbols->first; symbol; symbol = symbol->next) {
            void** value = symtab_find_or_insert(&keys, symbol->key);
            if (!*value) {
                if (a.slot_count == cap) {
                    cap = cap ? cap * 2 : 64;
                    a.slots = (slot*)xrealloc(a.slots, alloc_mul(cap, sizeof(slot)));
                }
                slot* s = &a.slots[a.slot_count];
                s->value = whole(0, 0);
                s->lo_moves = 0;
                s->hi_moves = 0;
                *value = (void*)(uintptr_t)(++a.slot_count);
            }
            p->slot_of[symbol->index] = (size_t)(uintptr_t)*value - 1;
        }
        ast_visit_stmts(progs[k], collect_def, p);
    }
    symtab_free(&keys);

    // READ can give any number of DATA in the programs
    bool any_data = false;
    a.data = whole(0, 0);
    for (size_t k = 0; k < count; ++k) {
        const ast_data_ref_array* data = &progs[k]->analysis.data;
        for (size_t i = 0; i < data->count; ++i) {
            const ast_data_item* item = data->items[i].item;
            if (!item->is_number) {
                continue;
            }
            const ast_known_int* known = &item->number.int_val;
            range r = known->good ? whole((double)known->value, (double)known->value)
                                  : not_whole();
            a.data = any_data ? join(a.data, r) : r;
            any_data = true;
        }
    }

    // The fixed point
    do {
        a.changed = false;
        for (size_t k = 0; k < count; ++k) {
            void* user[2] = { &a, &a.programs[k] };
            ast_visit_stmts(progs[k], visit_stmt, user);
        }
    } while (a.changed);

    // The results
    for (size_t k = 0; k < count; ++k) {
        program* p = &a.programs[k];
        for (ast_symbol* symbol = progs[k]->analysis.symbols.first; symbol;
             symbol = symbol->next) {
            if (is_numeric(symbol->type)) {
                symbol->known = known_of(a.slots[p->slot_of[symbol->index]].value);
            }
        }
        void* user[2] = { &a, p };
        ast_visit_stmts(progs[k], write_stmt, user);
    }

    for (size_t k = 0; k < count; ++k) {
        xfree(a.programs[k].slot_of);
        xfree(a.programs[k].defs);
    }
    xfree(a.programs);
    xfree(a.slots);
}
