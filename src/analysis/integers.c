#include <analysis/integers.h>
#include <ast.h>
#include <common.h>
#include <runtime.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>


// What is known about the values of a variable or an expression: 'whole' if
// they are all whole numbers, and between 'lo' and 'hi', which are -HUGE_VAL
// and HUGE_VAL for no bound. Bounds of whole numbers are exact, and within
// 2^53; bounds of others are widened by the rounding, and only kept within
// 1E300, as they are only for knowing that a value is far from an overflow.
// Not whole without bounds is the top of the lattice: the values may be
// anything. A variable starts at [0, 0], as it is 0 before it is set
typedef struct {
    bool    whole;
    double  lo;
    double  hi;
} range;


// The largest whole number up to which all whole numbers are exact in a
// double; a bound beyond it is no bound
#define EXACT       9007199254740992.0  // 2^53

// Bounds of numbers that need not be whole: beyond LARGE is no bound, far
// from an overflow at about 1.8E308, and each operation widens them by
// ROUNDING of their size, more than the rounding of a double, 2^-53
#define LARGE       1e300
#define ROUNDING    1e-15

// How many times a bound of a variable at the start of a block may move
// before it is widened to no bound, so the analysis ends also for A=A+1 in
// a loop
#define WIDEN_AFTER 3

// How many rounds narrow the results after the widening: each gives back
// bounds that conditions such as IF K<1000 set, one more step along the
// loops; any number of rounds is right
#define NARROW_ROUNDS 8


// The values of all variables at a place in the program, one range for each
// slot, or nothing if the place is never reached
typedef struct {
    bool    reached;
    range*  values;
} state;


// A DEF FN: the function, the slot of its parameter, its body, and the
// variables at all calls of it, with the parameter as its argument, from
// which its body is computed
typedef struct {
    const ast_symbol*   fn;
    size_t              param;
    ast_expr*           body;
    state               context;
} def_fn;


// A FOR: its block, the slot of its variable, the block where NEXT goes on
// in the loop (NULL if none), and the limit and step that it last gave, if
// it was reached
typedef struct {
    size_t                  block;
    size_t                  slot;
    bool                    integer;    // An integer variable
    const ast_basic_block*  loop;
    bool                    reached;
    range                   limit;
    range                   step;
    bool                    next_reached;   // The same, in a round of narrowing
    range                   next_limit;
    range                   next_step;
    size_t                  limit_slot;     // The slot of its limit, NO_PAIR if none
    bool                    in_sub;         // It may be done in a subroutine
} for_loop;


// A block of a program: the variables at its start, and in the next round
// of narrowing; whether it must be computed again, and how many times each
// bound has moved, for the widening. If it ends with RETURN, the blocks
// after the GOSUB it may return to
typedef struct {
    state                   in;
    state                   next_in;
    bool                    dirty;
    int*                    lo_moves;
    int*                    hi_moves;
    const ast_basic_block** returns;
    size_t                  return_count;
    size_t                  return_cap;
} block_info;


// One program of the complex: for each of its symbols, by index, its slot;
// its DEF FN, FOR and blocks
typedef struct {
    ast_prog*               prog;
    size_t*                 slot_of;
    size_t*                 shape_of;   // Arrays: the first slot of the shape,
                                        // NO_SHAPE if none
    def_fn*                 defs;
    size_t                  def_count;
    size_t                  def_cap;
    for_loop*               fors;
    size_t                  for_count;
    block_info*             blocks;
    const ast_stmt**        limit_fors;     // FOR with a slot of its limit
    size_t*                 limit_slots;
    size_t                  limit_count;
} program;


// The shape of an array is in slots of its own: whether it exists, 0 or 1,
// then the bound of each index, the largest it can be. At the start and
// after CLR, an array does not exist, and its bounds are those that a use
// gives it then: IMPLICIT_BOUND
#define NO_SHAPE        SIZE_MAX
#define IMPLICIT_BOUND  10


// The difference X-Y of a pair of variables is in a slot of its own, after
// those of the shapes, so IF J<=G tells that J-G is at least 1, and the sum
// X+Y in another, after all the differences. The pairs are those that the
// programs compare, add or subtract, at most MAX_PAIRS. A FOR with a limit
// of variables, as Y+C or N-I, has a slot of its own for the limit, L,
// after the shapes, with the pairs of its variable and L, and of L and each
// variable of the limit: NEXT tells that the variable is at most L, so in
// FOR J=1 TO I, J-I is at most 0, and in FOR J=0 TO N-I, I+J at most N
typedef struct {
    size_t  x;
    size_t  y;
} pair;

#define MAX_PAIRS   64
#define NO_PAIR     SIZE_MAX


// What the analysis is doing
typedef enum {
    widening,           // Finding a fixed point, widening bounds
    narrowing,          // Rounds that narrow it again
    writing,            // Writing the results
} phase_kind;


// The whole analysis
typedef struct {
    size_t      slot_count;
    program*    programs;
    size_t      count;
    range       data;       // What READ into a numeric variable can give
    int         fn_depth;   // FN in FN, to stop at a function that calls itself
    phase_kind  phase;
    bool        changed;    // In widening, a FOR changed; in narrowing, anything
    state       zeros;      // All variables 0, as at the start and after CLR
    state       summary;    // In writing: all values each variable takes:
                            // 0, as at the start and after CLR, and all
                            // that are put into it, which give the rest
    bool        recording;  // In writing: FN adds to the context of its DEF FN
    state       work;       // For computing a block
    state       temp;
    state       done;
    state       edge;
    double*     thresholds; // Whole numbers in the program, and one off
    size_t      threshold_count;
    size_t      threshold_cap;
    pair        pairs[MAX_PAIRS];
    size_t      pair_count;
    size_t      first_pair; // The slot of the difference of the first pair
    size_t      first_sum;  // The slot of the sum of the first pair
    size_t      first_limit;    // The slot of the first limit of a FOR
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


static double magnitude(double x)
{
    return x < 0 ? -x : x;
}


// Numbers between 'lo' and 'hi', not only whole ones, widened outwards by
// more than the rounding of the operation that gave them, so the bounds
// hold for what doubles compute. A bound beyond LARGE is none: a bound is
// only for knowing that a value is far from an overflow
static range real(double lo, double hi)
{
    lo -= magnitude(lo) * ROUNDING;
    hi += magnitude(hi) * ROUNDING;
    range r = { false, lo < -LARGE ? -HUGE_VAL : lo, hi > LARGE ? HUGE_VAL : hi };
    return r;
}


// Between 'lo' and 'hi', whole if 'is_whole', as an operation gives it
static range between(bool is_whole, double lo, double hi)
{
    return is_whole ? whole(lo, hi) : real(lo, hi);
}


// Between 'lo' and 'hi', which are exact, as bounds that are known already
static range exactly(bool is_whole, double lo, double hi)
{
    if (is_whole) {
        return whole(lo, hi);
    }
    range r = { false, lo < -LARGE ? -HUGE_VAL : lo, hi > LARGE ? HUGE_VAL : hi };
    return r;
}


static range join(range a, range b)
{
    return exactly(a.whole && b.whole, a.lo < b.lo ? a.lo : b.lo, a.hi > b.hi ? a.hi : b.hi);
}


// 'x' rounded down. Not floor(), so the analysis does not need the C math
// library. From 2^53, every double is whole
static double round_down(double x)
{
    if (!(magnitude(x) < EXACT)) {
        return x;
    }
    double t = (double)(int64_t)x;
    return t > x ? t - 1 : t;
}


// As an integer variable holds it, and as INT gives it: rounded down, so
// always whole
static range as_integer(range r)
{
    return r.whole ? r : whole(round_down(r.lo), round_down(r.hi));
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
    return between(a.whole && b.whole, a.lo + b.lo, a.hi + b.hi);
}


static range neg(range a)
{
    return exactly(a.whole, -a.hi, -a.lo);
}


// The least and greatest of the four corners 'p', or no bounds if one of
// them is not a number, as no bound divided by no bound
static range corners(bool is_whole, const double p[4])
{
    double lo = p[0];
    double hi = p[0];
    for (int i = 0; i < 4; ++i) {
        if (isnan(p[i])) {
            return is_whole ? any_whole() : not_whole();
        }
        lo = p[i] < lo ? p[i] : lo;
        hi = p[i] > hi ? p[i] : hi;
    }
    return between(is_whole, lo, hi);
}


static range mul(range a, range b)
{
    double p[4] = {
        bound_mul(a.lo, b.lo), bound_mul(a.lo, b.hi), bound_mul(a.hi, b.lo), bound_mul(a.hi, b.hi),
    };
    return corners(a.whole && b.whole, p);
}


// A/B, never whole: bounds only if B is never 0, with one sign
static range divide(range a, range b)
{
    if (!(b.lo > 0 || b.hi < 0)) {
        return not_whole();
    }
    double p[4] = { a.lo / b.lo, a.lo / b.hi, a.hi / b.lo, a.hi / b.hi };
    return corners(false, p);
}


// AND and OR, which round down their operands to whole numbers first
static range logic(range a, range b, bool is_and)
{
    a = as_integer(a);
    b = as_integer(b);
    if (a.lo >= -1 && a.hi <= 0 && b.lo >= -1 && b.hi <= 0) {
        return whole(-1, 0);                // Of conditions, as is usual
    }
    if (a.lo >= 0 && b.lo >= 0 && a.hi < EXACT && b.hi < EXACT) {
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


// INT(A/B) of whole A and B, where B is never 0 and has the same sign
// throughout: rounded down, between the quotients of the corners. With
// doubles, A/B is rounded, but INT of it is exactly A divided by B rounded
// down while A is within 2^53: if B does not go up in A, A/B is at least 1/B
// from a whole number, more than the rounding
static range int_div(range x, range y)
{
    if (!x.whole || !y.whole || !(y.lo > 0 || y.hi < 0)) {
        return as_integer(divide(x, y));
    }
    double q[4] = { x.lo / y.lo, x.lo / y.hi, x.hi / y.lo, x.hi / y.hi };
    range r = corners(true, q);
    return whole(round_down(r.lo), round_down(r.hi));
}


//-----------------------------------------------------------------------------
//  States
//-----------------------------------------------------------------------------

static state new_state(const analysis* a)
{
    state s;
    s.reached = false;
    s.values = xmalloc_array(range, a->slot_count + 1);
    return s;
}


static void copy_state(const analysis* a, state* to, const state* from)
{
    to->reached = from->reached;
    if (from->reached) {
        memcpy(to->values, from->values, a->slot_count * sizeof(range));
    }
}


static bool same_range(range x, range y)
{
    return x.whole == y.whole && x.lo == y.lo && x.hi == y.hi;
}


static bool same_state(const analysis* a, const state* x, const state* y)
{
    if (x->reached != y->reached) {
        return false;
    }
    for (size_t i = 0; x->reached && i < a->slot_count; ++i) {
        if (!same_range(x->values[i], y->values[i])) {
            return false;
        }
    }
    return true;
}


// 'to' may also be 'from': it becomes their join. Returns whether it changed
static bool join_into(const analysis* a, state* to, const state* from)
{
    if (!from->reached) {
        return false;
    }
    if (!to->reached) {
        copy_state(a, to, from);
        return true;
    }
    bool changed = false;
    for (size_t i = 0; i < a->slot_count; ++i) {
        range now = join(to->values[i], from->values[i]);
        if (!same_range(now, to->values[i])) {
            to->values[i] = now;
            changed = true;
        }
    }
    return changed;
}


static bool exact(double bound);


// The largest whole number in the program, or one off, at most 'bound',
// -HUGE_VAL if none: a bound that keeps moving down stops there, as at the
// limit of a loop
static double threshold_below(const analysis* a, double bound)
{
    double found = -HUGE_VAL;
    for (size_t i = 0; i < a->threshold_count && a->thresholds[i] <= bound; ++i) {
        found = a->thresholds[i];
    }
    return found;
}


// The smallest whole number in the program, or one off, at least 'bound',
// HUGE_VAL if none
static double threshold_above(const analysis* a, double bound)
{
    for (size_t i = 0; i < a->threshold_count; ++i) {
        if (a->thresholds[i] >= bound) {
            return a->thresholds[i];
        }
    }
    return HUGE_VAL;
}


// The start of the block 'b' may also have 'from': as join_into(), but a
// bound that keeps moving is widened to no bound
static bool widen_into(const analysis* a, block_info* b, const state* from)
{
    if (!from->reached) {
        return false;
    }
    if (!b->in.reached) {
        copy_state(a, &b->in, from);
        return true;
    }
    bool changed = false;
    for (size_t i = 0; i < a->slot_count; ++i) {
        range old = b->in.values[i];
        range now = join(old, from->values[i]);
        if (now.lo < old.lo && ++b->lo_moves[i] > WIDEN_AFTER) {
            now.lo = threshold_below(a, now.lo);
        }
        if (now.hi > old.hi && ++b->hi_moves[i] > WIDEN_AFTER) {
            now.hi = threshold_above(a, now.hi);
        }
        if (!same_range(now, old)) {
            b->in.values[i] = now;
            changed = true;
        }
    }
    return changed;
}


//-----------------------------------------------------------------------------
//  Expressions
//-----------------------------------------------------------------------------

static range eval(analysis* a, const program* p, state* s, const ast_expr* expr);
static bool is_scalar(const ast_expr* expr);


// The slot of the variable of the e_varref 'expr' in 'p'
static size_t slot_of(const program* p, const ast_expr* expr)
{
    return p->slot_of[expr->analysis.symbol->index];
}


// The slot of the difference of the variables of the slots 'x' and 'y',
// NO_PAIR if none; '*negated' if it is Y-X
static size_t find_pair(const analysis* a, size_t x, size_t y, bool* negated)
{
    for (size_t i = 0; i < a->pair_count; ++i) {
        if ((a->pairs[i].x == x && a->pairs[i].y == y)
                || (a->pairs[i].x == y && a->pairs[i].y == x)) {
            *negated = a->pairs[i].x != x;
            return a->first_pair + i;
        }
    }
    return NO_PAIR;
}


// What is known of X-Y in 's' from the slot of the pair, if there is one,
// and both are whole, so X-Y is exact; else any number
static range known_difference(const analysis* a, const state* s, size_t x, size_t y)
{
    bool negated;
    size_t k = find_pair(a, x, y, &negated);
    if (k == NO_PAIR || !s->values[x].whole || !s->values[y].whole) {
        return not_whole();
    }
    range d = s->values[k];
    return negated ? neg(d) : d;
}


// What is known of X+Y in 's', as known_difference()
static range known_sum(const analysis* a, const state* s, size_t x, size_t y)
{
    bool negated;
    size_t k = find_pair(a, x, y, &negated);
    if (k == NO_PAIR || !s->values[x].whole || !s->values[y].whole) {
        return not_whole();
    }
    return s->values[k - a->first_pair + a->first_sum];
}


// 'r', with the bounds of 'known' where they are closer. Both hold, so
// they meet, unless the place is never reached
static range meet(range r, range known)
{
    double lo = known.lo > r.lo ? known.lo : r.lo;
    double hi = known.hi < r.hi ? known.hi : r.hi;
    return lo <= hi ? exactly(r.whole, lo, hi) : r;
}


// FN in the variables 's': what the bodies of its DEF FN in 'p' can give,
// with the parameter as the argument. In writing, the variables are added
// to the context of each DEF FN, from which its body is written
static range eval_fn(analysis* a, const program* p, state* s, const ast_expr* expr)
{
    if (a->fn_depth > 8 || expr->arguments.count == 0) {
        return not_whole();
    }
    range arg = eval(a, p, s, expr->arguments.items[0]);
    ++a->fn_depth;
    bool any = false;
    range r = whole(0, 0);
    for (size_t i = 0; i < p->def_count; ++i) {
        def_fn* def = &p->defs[i];
        if (def->fn != expr->analysis.symbol) {
            continue;
        }
        range saved = s->values[def->param];
        s->values[def->param] = arg;
        if (a->phase == writing && a->recording) {
            join_into(a, &def->context, s);
            a->summary.values[def->param] = join(a->summary.values[def->param], arg);
        }
        range body = eval(a, p, s, def->body);
        s->values[def->param] = saved;
        r = any ? join(r, body) : body;
        any = true;
    }
    --a->fn_depth;
    // Without a DEF FN, FN stops the program, so it gives nothing
    return r;
}


// What 'number', a literal or an item of DATA, is: whole if it is
static range literal(const ast_known_number* number)
{
    const ast_known_int* known = &number->int_val;
    if (known->good) {
        return whole((double)known->value, (double)known->value);
    }
    return number->got_value ? exactly(false, number->value, number->value) : not_whole();
}


static range eval(analysis* a, const program* p, state* s, const ast_expr* expr)
{
    const ast_expr* const* arg = (const ast_expr* const*)expr->arguments.items;
    switch (expr->tag) {
        case e_number:
            return literal(&expr->known.number);
        case e_varref:
            // An element of an array: what any element holds
            return s->values[slot_of(p, expr)];
        case e_unary_plus:
            return eval(a, p, s, arg[0]);
        case e_unary_minus:
            return neg(eval(a, p, s, arg[0]));
        case e_add: {
            range r = add(eval(a, p, s, arg[0]), eval(a, p, s, arg[1]));
            if (is_scalar(arg[0]) && is_scalar(arg[1]) && r.whole) {
                r = meet(r, known_sum(a, s, slot_of(p, arg[0]), slot_of(p, arg[1])));
            }
            return r;
        }
        case e_sub: {
            range r = add(eval(a, p, s, arg[0]), neg(eval(a, p, s, arg[1])));
            if (is_scalar(arg[0]) && is_scalar(arg[1]) && r.whole) {
                r = meet(r, known_difference(a, s, slot_of(p, arg[0]), slot_of(p, arg[1])));
            }
            return r;
        }
        case e_mul:
            return mul(eval(a, p, s, arg[0]), eval(a, p, s, arg[1]));
        case e_NOT: {
            // NOT X is -X-1 of X rounded down
            range x = as_integer(eval(a, p, s, arg[0]));
            return add(neg(x), whole(-1, -1));
        }
        case e_AND:
        case e_OR:
            return logic(eval(a, p, s, arg[0]), eval(a, p, s, arg[1]), expr->tag == e_AND);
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
            if (arg[0]->tag == e_div) {
                return int_div(eval(a, p, s, arg[0]->arguments.items[0]),
                               eval(a, p, s, arg[0]->arguments.items[1]));
            }
            return as_integer(eval(a, p, s, arg[0]));
        case e_ABS: {
            range x = eval(a, p, s, arg[0]);
            double lo = x.lo >= 0 ? x.lo : x.hi <= 0 ? -x.hi : 0;
            double hi = -x.lo > x.hi ? -x.lo : x.hi;
            return exactly(x.whole, lo, hi);
        }
        case e_div:
            return divide(eval(a, p, s, arg[0]), eval(a, p, s, arg[1]));
        case e_RND:
            return exactly(false, 0, 1);
        case e_SIN:
        case e_COS:
            return exactly(false, -1, 1);
        case e_ATN:
            return exactly(false, -1.5707963267948968, 1.5707963267948968);
        case e_SQR: {
            // The root of a number from 0 is at most the number, or 1
            range x = eval(a, p, s, arg[0]);
            double hi = x.hi > 1 ? x.hi : 1;
            return exactly(false, 0, hi);
        }
        case e_SGN:
            return whole(-1, 1);
        case e_LEN:
            // A string has at most BSTR_MAX_POINTS characters
            return whole(0, BSTR_MAX_POINTS);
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
            return eval_fn(a, p, s, expr);
        default:
            // The division, the power, and functions such as RND and VAL
            return not_whole();
    }
}


//-----------------------------------------------------------------------------
//  Conditions
//-----------------------------------------------------------------------------

static bool is_comparison(expr_tag tag)
{
    return tag == e_eq || tag == e_ne || tag == e_lt || tag == e_le || tag == e_gt
           || tag == e_ge;
}


// Whether 'expr' can only be -1 or 0: a comparison, or AND, OR or NOT of
// such, which then work as in logic
static bool is_truth(const ast_expr* expr)
{
    switch (expr->tag) {
        case e_AND:
        case e_OR:
            return is_truth(expr->arguments.items[0]) && is_truth(expr->arguments.items[1]);
        case e_NOT:
            return is_truth(expr->arguments.items[0]);
        case e_always_true:
            return true;
        default:
            return is_comparison(expr->tag);
    }
}


// The comparison that is true when 'tag' is false
static expr_tag negated(expr_tag tag)
{
    switch (tag) {
        case e_lt:  return e_ge;
        case e_le:  return e_gt;
        case e_gt:  return e_le;
        case e_ge:  return e_lt;
        case e_eq:  return e_ne;
        default:    return e_eq;
    }
}


// The comparison 'tag' with its sides swapped
static expr_tag mirrored(expr_tag tag)
{
    switch (tag) {
        case e_lt:  return e_gt;
        case e_le:  return e_ge;
        case e_gt:  return e_lt;
        case e_ge:  return e_le;
        default:    return tag;
    }
}


// Whether 'expr' is a numeric variable, not an element of an array
static bool is_scalar(const ast_expr* expr)
{
    return expr->tag == e_varref && expr->arguments.count == 0 && expr->result == r_number;
}


// A bound that a condition gives, if it is exact as a double
static bool exact(double bound)
{
    return bound >= -EXACT && bound <= EXACT;
}


// The variable of 'slot' is 'tag' to a value in 'r': its range in 's'
// narrows, and if nothing is left, 's' is never reached. Only whole numbers
// are narrowed, as the bounds of others are not known
static void narrow_var(state* s, size_t slot, expr_tag tag, range r)
{
    range* x = &s->values[slot];
    double lo = x->lo;
    double hi = x->hi;
    // The bound that 'x' gets: for a whole number, the next whole number on
    // the right side; for others, the bound of 'r'
    double below = r.hi;    // For < and <=
    double above = r.lo;    // For > and >=
    if (x->whole) {
        double t = round_down(r.hi);
        below = tag == e_lt && t == r.hi ? t - 1 : t;
        t = round_down(r.lo);
        above = tag == e_gt ? t + 1 : t == r.lo ? t : t + 1;
        if (!exact(below)) {
            below = HUGE_VAL;
        }
        if (!exact(above)) {
            above = -HUGE_VAL;
        }
    }
    switch (tag) {
        case e_lt:
        case e_le:
            hi = below < hi ? below : hi;
            break;
        case e_gt:
        case e_ge:
            lo = above > lo ? above : lo;
            break;
        case e_eq:
            if (x->whole) {
                // As for <= and >=
                double t = round_down(r.hi);
                below = exact(t) ? t : HUGE_VAL;
            }
            hi = below < hi ? below : hi;
            lo = above > lo ? above : lo;
            break;
        case e_ne:
            // Only a single whole value at a bound narrows
            if (x->whole && r.whole && r.lo == r.hi && lo == r.lo && exact(lo + 1)) {
                lo += 1;
            }
            if (x->whole && r.whole && r.lo == r.hi && hi == r.lo && exact(hi - 1)) {
                hi -= 1;
            }
            break;
        default:
            break;
    }
    if (lo > hi) {
        s->reached = false;
    } else {
        x->lo = lo;
        x->hi = hi;
    }
}


// A whole constant: its value in '*value'
static bool whole_constant(const ast_expr* expr, double* value)
{
    if (expr->tag != e_number) {
        return false;
    }
    range r = literal(&expr->known.number);
    *value = r.lo;
    return r.whole && r.lo == r.hi;
}


// Narrow the variable of 'expr' where 'expr' compares by 'tag' to a value
// in 'r': as narrow_var() for a variable, and through X+C, X-C, C*X and X+X,
// with C whole and, to multiply, more than 0, as IF I+I>N narrows I. Only
// for whole 'r', where each step is exact
static void narrow_linear(state* s, const program* p, const ast_expr* expr, expr_tag tag,
                          range r)
{
    for (int depth = 0; depth < 8; ++depth) {
        if (is_scalar(expr)) {
            narrow_var(s, slot_of(p, expr), tag, r);
            return;
        }
        if (!r.whole) {
            return;
        }
        const ast_expr* const* arg = (const ast_expr* const*)expr->arguments.items;
        double c;
        switch (expr->tag) {
            case e_unary_plus:
                expr = arg[0];
                break;
            case e_add:
                if (whole_constant(arg[1], &c) || whole_constant(arg[0], &c)) {
                    expr = whole_constant(arg[1], &c) ? arg[0] : arg[1];
                    r = add(r, whole(-c, -c));
                } else if (is_scalar(arg[0]) && is_scalar(arg[1])
                           && arg[0]->analysis.symbol == arg[1]->analysis.symbol) {
                    // X+X is 2*X
                    narrow_var(s, slot_of(p, arg[0]), tag, real(r.lo / 2, r.hi / 2));
                    return;
                } else {
                    return;
                }
                break;
            case e_sub:
                if (!whole_constant(arg[1], &c)) {
                    return;
                }
                expr = arg[0];
                r = add(r, whole(c, c));
                break;
            case e_mul:
                if (whole_constant(arg[1], &c) && c > 0 && is_scalar(arg[0])) {
                    narrow_var(s, slot_of(p, arg[0]), tag, real(r.lo / c, r.hi / c));
                } else if (whole_constant(arg[0], &c) && c > 0 && is_scalar(arg[1])) {
                    narrow_var(s, slot_of(p, arg[1]), tag, real(r.lo / c, r.hi / c));
                }
                return;
            default:
                return;
        }
    }
}


// Whether 'expr' is a variable plus a whole constant: X, X+C, C+X or X-C.
// The slot of X in '*slot', and C in '*c'
static bool var_plus_constant(const program* p, const ast_expr* expr, size_t* slot, double* c)
{
    const ast_expr* const* arg = (const ast_expr* const*)expr->arguments.items;
    *c = 0;
    if (expr->tag == e_unary_plus) {
        return var_plus_constant(p, arg[0], slot, c);
    }
    if (expr->tag == e_add && is_scalar(arg[0]) && whole_constant(arg[1], c)) {
        expr = arg[0];
    } else if (expr->tag == e_add && is_scalar(arg[1]) && whole_constant(arg[0], c)) {
        expr = arg[1];
    } else if (expr->tag == e_sub && is_scalar(arg[0]) && whole_constant(arg[1], c)) {
        *c = -*c;
        expr = arg[0];
    }
    if (!is_scalar(expr)) {
        return false;
    }
    *slot = slot_of(p, expr);
    return true;
}


// X-Y 'tag' 'c', where X and Y are whole, narrows the difference of the
// pair of X and Y, if they are one
static void narrow_difference(analysis* a, state* s, size_t x, size_t y, expr_tag tag, double c)
{
    bool negated;
    size_t k = find_pair(a, x, y, &negated);
    if (k == NO_PAIR || !s->values[x].whole || !s->values[y].whole) {
        return;
    }
    // The difference of whole numbers is whole
    range* d = &s->values[k];
    if (!d->whole) {
        *d = whole(-round_down(-d->lo), round_down(d->hi));
    }
    narrow_var(s, k, negated ? mirrored(tag) : tag, whole(negated ? -c : c, negated ? -c : c));
}


// What the differences X-V and V-Y tell of X-Y, and X-V and the sum V+Y of
// X+Y, for each pair of X and Y where they are known
static void close_through(analysis* a, state* s, size_t x, size_t v)
{
    if (!s->reached) {
        return;
    }
    range xv = known_difference(a, s, x, v);
    if (!xv.whole) {
        return;
    }
    for (size_t i = 0; i < a->pair_count; ++i) {
        const pair* q = &a->pairs[i];
        if (q->x != x && q->y != x) {
            continue;
        }
        size_t y = q->x == x ? q->y : q->x;
        if (y == v) {
            continue;
        }
        range vy = known_difference(a, s, v, y);
        range* slot;
        if (vy.whole) {
            range d = add(xv, vy);
            slot = &s->values[a->first_pair + i];
            *slot = meet(*slot, q->x == x ? d : neg(d));
        }
        // X+Y is X-V plus V+Y
        range sum = add(xv, known_sum(a, s, v, y));
        if (sum.whole) {
            slot = &s->values[a->first_sum + i];
            *slot = meet(*slot, sum);
        }
    }
}


// X+C1 'tag' Y+C2 narrows X-Y, if they are a pair and whole: X-Y 'tag'
// C2-C1
static void narrow_pair(analysis* a, const program* p, state* s, const ast_expr* left,
                        const ast_expr* right, expr_tag tag)
{
    size_t x, y;
    double c1, c2;
    if (!var_plus_constant(p, left, &x, &c1) || !var_plus_constant(p, right, &y, &c2) || x == y) {
        return;
    }
    if (exact(c2 - c1)) {
        narrow_difference(a, s, x, y, tag, c2 - c1);
    }
}


// X+Y 'tag' a value in 'r' narrows X+Y, if they are a pair and whole
static void narrow_sum(analysis* a, const program* p, state* s, const ast_expr* expr,
                       expr_tag tag, range r)
{
    const ast_expr* const* arg = (const ast_expr* const*)expr->arguments.items;
    if (expr->tag != e_add || !is_scalar(arg[0]) || !is_scalar(arg[1]) || !r.whole) {
        return;
    }
    size_t x = slot_of(p, arg[0]);
    size_t y = slot_of(p, arg[1]);
    bool negated;
    size_t k = find_pair(a, x, y, &negated);
    if (x == y || k == NO_PAIR || !s->values[x].whole || !s->values[y].whole) {
        return;
    }
    k = k - a->first_pair + a->first_sum;
    range* sum = &s->values[k];
    if (!sum->whole) {
        *sum = whole(-round_down(-sum->lo), round_down(sum->hi));
    }
    narrow_var(s, k, tag, r);
}


// The variables 's' where the condition 'cond' is 'truth': narrowed by
// comparisons of a variable, as in IF K<1000, or of X+C, X-C, C*X or X+X,
// and the difference of a pair, as in IF J<=G
static void narrow(analysis* a, const program* p, state* s, const ast_expr* cond, bool truth)
{
    const ast_expr* const* arg = (const ast_expr* const*)cond->arguments.items;
    switch (cond->tag) {
        case e_eq:
        case e_ne:
        case e_lt:
        case e_le:
        case e_gt:
        case e_ge: {
            if (arg[0]->result != r_number) {
                return;
            }
            expr_tag tag = truth ? cond->tag : negated(cond->tag);
            range left = eval(a, p, s, arg[0]);
            range right = eval(a, p, s, arg[1]);
            narrow_linear(s, p, arg[0], tag, right);
            narrow_linear(s, p, arg[1], mirrored(tag), left);
            if (s->reached) {
                narrow_pair(a, p, s, arg[0], arg[1], tag);
            }
            if (s->reached) {
                narrow_sum(a, p, s, arg[0], tag, right);
            }
            if (s->reached) {
                narrow_sum(a, p, s, arg[1], mirrored(tag), left);
            }
            return;
        }
        case e_AND:
        case e_OR:
            // Both sides are true when AND of truths is, and both false
            // when OR is
            if (truth == (cond->tag == e_AND) && is_truth(cond)) {
                narrow(a, p, s, arg[0], truth);
                narrow(a, p, s, arg[1], truth);
            }
            return;
        case e_NOT:
            if (is_truth(arg[0])) {
                narrow(a, p, s, arg[0], !truth);
            }
            return;
        case e_varref:
            if (is_scalar(cond)) {
                narrow_var(s, slot_of(p, cond), truth ? e_ne : e_eq, whole(0, 0));
            }
            return;
        default:
            return;
    }
}


//-----------------------------------------------------------------------------
//  Statements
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


// 'r' as bounds of a number
static ast_known_real real_of(range r)
{
    ast_known_real known;
    known.good = r.lo != -HUGE_VAL && r.hi != HUGE_VAL;
    known.min_value = known.good ? r.lo : 0;
    known.max_value = known.good ? r.hi : 0;
    return known;
}


// Whether the element of an array 'expr', an e_varref with indices, is
// always within it in the variables 's': the array exists, and each index is
// from 0 to its bound. An index that is not whole counts as it is rounded
// down, as it is used
static bool within_bounds(analysis* a, const program* p, state* s, const ast_expr* expr)
{
    size_t base = p->shape_of[expr->analysis.symbol->index];
    if (base == NO_SHAPE) {
        return false;
    }
    range made = s->values[base];
    if (!made.whole || made.lo < 1) {
        return false;
    }
    // FN in an index is not added to the context of its DEF FN again
    bool recording = a->recording;
    a->recording = false;
    bool within = true;
    for (size_t i = 0; within && i < expr->arguments.count; ++i) {
        range index = eval(a, p, s, expr->arguments.items[i]);
        range bound = s->values[base + 1 + i];
        within = bound.whole && bound.lo != -HUGE_VAL && index.lo >= 0
                 && (index.whole ? index.hi <= bound.lo : index.hi < bound.lo + 1);
    }
    a->recording = recording;
    return within;
}


// In writing: what is known about each numeric expression in 'expr' and
// below, in the variables 's', and whether each element of an array is
// within it, at all places where it is reached
static void write_expr(analysis* a, const program* p, state* s, ast_expr* expr)
{
    if (a->phase != writing) {
        return;
    }
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        write_expr(a, p, s, expr->arguments.items[i]);
    }
    if (expr->tag == e_varref && expr->arguments.count > 0 && expr->analysis.symbol) {
        bool within = within_bounds(a, p, s, expr);
        expr->analysis.in_bounds = expr->analysis.bounds_seen ? expr->analysis.in_bounds && within
                                                              : within;
        expr->analysis.bounds_seen = true;
    }
    if (expr->result == r_number && expr->tag != e_number) {
        range r = eval(a, p, s, expr);
        expr->known.number.int_val = known_of(r);
        expr->known.number.real = real_of(r);
    }
}


static range plus_var(analysis* a, const program* p, state* s, const ast_expr* expr,
                      size_t other, int depth);


// Two ways of computing the same value: what both tell, of those that are
// whole, as only they are known; not whole if neither is
static range either(range x, range y)
{
    if (!x.whole) {
        return y;
    }
    return y.whole ? meet(x, y) : x;
}


// What 'expr' minus the variable of the slot 'other' is in 's', from what is
// known of differences: Y+T minus Y is T, and X+T minus Y is X-Y plus T, if
// X and Y are a pair. Not whole if not known
static range minus_var(analysis* a, const program* p, state* s, const ast_expr* expr,
                       size_t other, int depth)
{
    const ast_expr* const* arg = (const ast_expr* const*)expr->arguments.items;
    if (depth > 8 || !s->values[other].whole) {
        return not_whole();
    }
    switch (expr->tag) {
        case e_unary_plus:
            return minus_var(a, p, s, arg[0], other, depth + 1);
        case e_varref:
            if (!is_scalar(expr)) {
                return not_whole();
            }
            if (slot_of(p, expr) == other) {
                return whole(0, 0);
            }
            return known_difference(a, s, slot_of(p, expr), other);
        case e_add:
            return either(add(minus_var(a, p, s, arg[0], other, depth + 1), eval(a, p, s, arg[1])),
                          add(eval(a, p, s, arg[0]), minus_var(a, p, s, arg[1], other, depth + 1)));
        case e_sub:
            // A-B minus Y is also A minus B+Y
            return either(add(minus_var(a, p, s, arg[0], other, depth + 1),
                              neg(eval(a, p, s, arg[1]))),
                          add(eval(a, p, s, arg[0]),
                              neg(plus_var(a, p, s, arg[1], other, depth + 1))));
        default:
            return not_whole();
    }
}


// What 'expr' plus the variable of the slot 'other' is in 's', as
// minus_var(): N-I plus I is N, and X+T plus Y is X+Y plus T
static range plus_var(analysis* a, const program* p, state* s, const ast_expr* expr,
                      size_t other, int depth)
{
    const ast_expr* const* arg = (const ast_expr* const*)expr->arguments.items;
    if (depth > 8 || !s->values[other].whole) {
        return not_whole();
    }
    switch (expr->tag) {
        case e_unary_plus:
            return plus_var(a, p, s, arg[0], other, depth + 1);
        case e_varref:
            if (!is_scalar(expr) || slot_of(p, expr) == other) {
                return not_whole();
            }
            return known_sum(a, s, slot_of(p, expr), other);
        case e_add:
            return either(add(plus_var(a, p, s, arg[0], other, depth + 1), eval(a, p, s, arg[1])),
                          add(eval(a, p, s, arg[0]), plus_var(a, p, s, arg[1], other, depth + 1)));
        case e_sub:
            // A-B plus Y is also A minus B-Y
            return either(add(plus_var(a, p, s, arg[0], other, depth + 1),
                              neg(eval(a, p, s, arg[1]))),
                          add(eval(a, p, s, arg[0]),
                              neg(minus_var(a, p, s, arg[1], other, depth + 1))));
        default:
            return not_whole();
    }
}


// What is known of the variable of a slot minus, and plus, the other of each
// pair of it, if it is whole
typedef struct {
    range   minus[MAX_PAIRS];
    range   plus[MAX_PAIRS];
} found_pairs;


// Nothing known of any pair
static void found_nothing(found_pairs* found)
{
    for (size_t i = 0; i < MAX_PAIRS; ++i) {
        found->minus[i] = not_whole();
        found->plus[i] = not_whole();
    }
}


// The variable of the slot 'k' gets the values 'r' in 's', and each pair
// of it the difference and sum: from the variables, and what 'found' tells
static void set_var(analysis* a, state* s, size_t k, range r, const found_pairs* found)
{
    s->values[k] = r;
    for (size_t i = 0; i < a->pair_count; ++i) {
        const pair* q = &a->pairs[i];
        if (q->x != k && q->y != k) {
            continue;
        }
        size_t other = q->x == k ? q->y : q->x;
        range d = add(r, neg(s->values[other]));
        if (found->minus[i].whole) {
            d = meet(found->minus[i], d);
        }
        s->values[a->first_pair + i] = q->x == k ? d : neg(d);
        range sum = add(r, s->values[other]);
        if (found->plus[i].whole) {
            sum = meet(found->plus[i], sum);
        }
        s->values[a->first_sum + i] = sum;
    }
}


// The slot 'k' gets 'r', from 'value', or NULL if not from an expression,
// with what the value tells of the differences of its pairs
static void set_from(analysis* a, const program* p, state* s, size_t k, range r,
                     const ast_expr* value)
{
    // What the value minus and plus the other of each pair is, before it
    // is set. Whole, so it is exact, also as an integer
    found_pairs found;
    found_nothing(&found);
    for (size_t i = 0; value && i < a->pair_count; ++i) {
        const pair* q = &a->pairs[i];
        if (q->x == k || q->y == k) {
            size_t other = q->x == k ? q->y : q->x;
            found.minus[i] = minus_var(a, p, s, value, other, 0);
            found.plus[i] = plus_var(a, p, s, value, other, 0);
        }
    }
    set_var(a, s, k, r, &found);
}


// A value 'r' is put into the variable of 'target', an e_varref, from
// 'value', or NULL if it is not from an expression. A variable then holds
// it; an array holds it besides what it did, in another element
static void assign(analysis* a, const program* p, state* s, const ast_expr* target, range r,
                   const ast_expr* value)
{
    varref_type type = target->src.varref.type;
    if (type == v_integer || type == v_integer_array) {
        r = as_integer(r);
    }
    size_t k = slot_of(p, target);
    if (a->phase == writing) {
        a->summary.values[k] = join(a->summary.values[k], r);
    }
    if (target->arguments.count > 0) {
        s->values[k] = join(s->values[k], r);
        return;
    }
    set_from(a, p, s, k, r, value);
}


// What the checks in 'expr' tell when the program goes on after it: a
// divisor is not 0, so the program stops if it always is; the number of SQR
// is not negative, that of LOG greater than 0, and an index not negative.
// The bodies of DEF FN are not followed. Every part of an expression is
// computed, so the checks of all its parts are made
static void learn_checks(analysis* a, const program* p, state* s, const ast_expr* expr)
{
    const ast_expr* const* arg = (const ast_expr* const*)expr->arguments.items;
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        learn_checks(a, p, s, arg[i]);
    }
    switch (expr->tag) {
        case e_div: {
            range divisor = eval(a, p, s, arg[1]);
            if (divisor.whole && divisor.lo == 0 && divisor.hi == 0) {
                s->reached = false;
            } else if (is_scalar(arg[1])) {
                narrow_var(s, slot_of(p, arg[1]), e_ne, whole(0, 0));
            }
            break;
        }
        case e_SQR:
            if (is_scalar(arg[0])) {
                narrow_var(s, slot_of(p, arg[0]), e_ge, whole(0, 0));
            }
            break;
        case e_LOG:
            if (is_scalar(arg[0])) {
                narrow_var(s, slot_of(p, arg[0]), e_gt, whole(0, 0));
            }
            break;
        case e_varref:
            for (size_t i = 0; i < expr->arguments.count; ++i) {
                if (is_scalar(arg[i])) {
                    narrow_var(s, slot_of(p, arg[i]), e_ge, whole(0, 0));
                }
            }
            // An array exists after a use of it, which made it if it did not
            if (expr->arguments.count > 0 && expr->analysis.symbol
                && p->shape_of[expr->analysis.symbol->index] != NO_SHAPE) {
                s->values[p->shape_of[expr->analysis.symbol->index]] = whole(1, 1);
            }
            break;
        default:
            break;
    }
}


// The FOR at the end of the block 'block' of 'p'
static for_loop* for_of(program* p, size_t block)
{
    for (size_t i = 0; i < p->for_count; ++i) {
        if (p->fors[i].block == block) {
            return &p->fors[i];
        }
    }
    panic("for_of(): a FOR that was not found");
    return NULL;
}


// The FOR 'f' gave the limit and step 'limit' and 'step'
static void record_for(analysis* a, for_loop* f, range limit, range step)
{
    switch (a->phase) {
        case widening:
            if (!f->reached) {
                f->reached = true;
                f->limit = limit;
                f->step = step;
                a->changed = true;
            } else if (!same_range(join(f->limit, limit), f->limit)
                       || !same_range(join(f->step, step), f->step)) {
                f->limit = join(f->limit, limit);
                f->step = join(f->step, step);
                a->changed = true;
            }
            break;
        case narrowing:
            f->next_limit = f->next_reached ? join(f->next_limit, limit) : limit;
            f->next_step = f->next_reached ? join(f->next_step, step) : step;
            f->next_reached = true;
            break;
        case writing:
            break;
    }
}


// The statement 'stmt' of 'p' changes the variables 's'. Nothing is done
// here for where it goes on, at the end of a block
static void run_stmt(analysis* a, program* p, state* s, ast_stmt* stmt)
{
    ast_expr* const* param = (ast_expr* const*)stmt->param.items;
    size_t count = stmt->param.count;
    if (stmt->tag != s_DEF && stmt->tag != s_FOR && stmt->tag != s_DIM) {
        // The body of DEF FN is written from its calls. What is known of
        // an expression is written before its own checks tell more
        for (size_t i = 0; i < count; ++i) {
            write_expr(a, p, s, param[i]);
        }
        for (size_t i = 0; i < count; ++i) {
            learn_checks(a, p, s, param[i]);
        }
    } else if (stmt->tag == s_DIM) {
        for (size_t i = 0; i < count; ++i) {
            write_expr(a, p, s, param[i]);
        }
    }
    switch (stmt->tag) {
        case s_LET:
            if (param[0]->tag == e_varref && param[0]->result == r_number) {
                assign(a, p, s, param[0], eval(a, p, s, param[1]), param[1]);
            }
            break;
        case s_FOR: {
            // As on the C64: the variable is set, then TO and STEP computed
            write_expr(a, p, s, param[0]);
            write_expr(a, p, s, param[1]);
            range start = eval(a, p, s, param[1]);
            learn_checks(a, p, s, param[1]);
            assign(a, p, s, param[0], start, param[1]);
            for (size_t i = 2; i < count; ++i) {
                write_expr(a, p, s, param[i]);
            }
            for (size_t i = 2; i < count; ++i) {
                learn_checks(a, p, s, param[i]);
            }
            range limit = eval(a, p, s, param[2]);
            range step = count > 3 ? eval(a, p, s, param[3]) : whole(1, 1);
            for_loop* f = for_of(p, stmt->analysis.block->index);
            if (f->limit_slot != NO_PAIR) {
                set_from(a, p, s, f->limit_slot, limit, param[2]);
            }
            record_for(a, f, limit, step);
            break;
        }
        case s_READ:
            for (size_t i = 0; i < count; ++i) {
                if (param[i]->result == r_number) {
                    assign(a, p, s, param[i], a->data, NULL);
                }
            }
            break;
        case s_GET:
        case s_GET_hash:
            // A digit is its value, and other keys 0, or an error
            for (size_t i = stmt->tag == s_GET_hash ? 1 : 0; i < count; ++i) {
                if (param[i]->result == r_number) {
                    assign(a, p, s, param[i], whole(0, 9), NULL);
                }
            }
            break;
        case s_INPUT:
        case s_INPUT_hash:
            for (size_t i = stmt->tag == s_INPUT_hash ? 1 : 0; i < count; ++i) {
                if (param[i]->tag == e_varref && param[i]->result == r_number) {
                    assign(a, p, s, param[i], not_whole(), NULL);
                }
            }
            break;
        case s_DIM:
            // The array exists after it, with the bounds of its indices,
            // rounded down; one that existed stops the program
            for (size_t i = 0; i < count; ++i) {
                const ast_expr* dim = param[i];
                if (dim->tag != e_varref || dim->arguments.count == 0 || !dim->analysis.symbol) {
                    continue;
                }
                size_t base = p->shape_of[dim->analysis.symbol->index];
                if (base == NO_SHAPE) {
                    continue;
                }
                for (size_t d = 0; d < dim->arguments.count; ++d) {
                    s->values[base + 1 + d] = as_integer(eval(a, p, s, dim->arguments.items[d]));
                }
                s->values[base] = whole(1, 1);
            }
            break;
        case s_CLR:
            copy_state(a, s, &a->zeros);
            break;
        default:
            break;
    }
}


// The variables 's' reach the start of the block 'k' of 'q'
static void push(analysis* a, program* q, size_t k, const state* s)
{
    if (!s->reached) {
        return;
    }
    block_info* b = &q->blocks[k];
    switch (a->phase) {
        case widening:
            if (widen_into(a, b, s)) {
                b->dirty = true;
            }
            break;
        case narrowing:
            join_into(a, &b->next_in, s);
            break;
        case writing:
            break;
    }
}


// The variables 's' go on along the edges of 'block' of 'p' of 'kind', or of
// any kind but edge_resume if 'kind' is edge_undefined
static void push_edges(analysis* a, program* p, const ast_basic_block* block, edge_kind kind,
                       const state* s)
{
    for (size_t e = 0; e < block->edge_count; ++e) {
        const ast_edge* edge = &block->edges[e];
        if (edge->target && (kind == edge_undefined ? edge->kind != edge_resume
                                                    : edge->kind == kind)) {
            push(a, p, edge->target->index, s);
        }
    }
}


// NEXT of the FOR 'f' in 's': the loop goes on if the variable has not
// passed the limit in the direction of the step, else it is done. With a
// slot of the limit, its difference from the variable narrows too, and
// what that tells of the differences of the variable from others
static void narrow_loop(analysis* a, state* s, const for_loop* f, bool goes_on)
{
    expr_tag tag;
    if (f->step.lo > 0) {
        tag = goes_on ? e_le : e_gt;
    } else if (f->step.hi < 0) {
        tag = goes_on ? e_ge : e_lt;
    } else {
        return;
    }
    narrow_var(s, f->slot, tag, f->limit);
    if (f->limit_slot != NO_PAIR && s->reached) {
        narrow_difference(a, s, f->slot, f->limit_slot, tag, 0);
        close_through(a, s, f->slot, f->limit_slot);
    }
}


// Whether 'm' has the FOR or GOSUB that ends the block 'block'
static bool matched(const ast_matches* m, size_t block)
{
    for (size_t i = 0; i < m->count; ++i) {
        if (m->stmts[i]->analysis.block->index == block) {
            return true;
        }
    }
    return false;
}


// NEXT 'stmt' at the end of a block of 'p', with the variables 's': for each
// of its variables, or the innermost FOR, the step of each FOR that it may
// be is added, and the loop of that FOR goes on, or NEXT goes on to its next
// variable when it is done
static void run_next(analysis* a, program* p, const ast_basic_block* block, const ast_stmt* stmt,
                     state* s)
{
    size_t vars = stmt->param.count;
    for (size_t v = 0; v < (vars > 0 ? vars : 1); ++v) {
        a->done.reached = false;
        // The FOR that analyse_stack() found NEXT may match, or if the stack
        // is not known, any of its variable
        const ast_matches* m = stmt->analysis.matches ? &stmt->analysis.matches[v] : NULL;
        bool known = m && m->known;
        for (size_t i = 0; i < p->for_count; ++i) {
            const for_loop* f = &p->fors[i];
            if (!f->reached || (vars > 0 && f->slot != slot_of(p, stmt->param.items[v]))
                    || (known && !matched(m, f->block))) {
                continue;
            }
            state* t = &a->temp;
            copy_state(a, t, s);
            range value = add(t->values[f->slot], f->step);
            // The differences and sums of its pairs move by the step
            found_pairs found_here;
            found_pairs* found = &found_here;
            found_nothing(found);
            for (size_t j = 0; j < a->pair_count; ++j) {
                const pair* q = &a->pairs[j];
                if (q->x == f->slot || q->y == f->slot) {
                    size_t other = q->x == f->slot ? q->y : q->x;
                    found->minus[j] = add(known_difference(a, t, f->slot, other), f->step);
                    found->plus[j] = add(known_sum(a, t, f->slot, other), f->step);
                }
            }
            set_var(a, t, f->slot, f->integer ? as_integer(value) : value, found);
            if (a->phase == writing) {
                a->summary.values[f->slot] = join(a->summary.values[f->slot],
                                                  t->values[f->slot]);
            }
            copy_state(a, &a->edge, t);
            narrow_loop(a, &a->edge, f, false);
            join_into(a, &a->done, &a->edge);
            narrow_loop(a, t, f, true);
            if (f->loop) {
                push(a, p, f->loop->index, t);
            }
        }
        // Without a FOR, NEXT stops with an error
        copy_state(a, s, &a->done);
        if (!s->reached) {
            return;
        }
    }
    push_edges(a, p, block, edge_done, s);
}


// The block 'k' of 'p', from the variables at its start: its statements,
// and where it goes on
static void run_block(analysis* a, program* p, size_t k)
{
    const ast_basic_block* block = p->prog->analysis.cfg.blocks[k];
    state* s = &a->work;
    copy_state(a, s, &p->blocks[k].in);
    if (!s->reached) {
        return;
    }
    for (size_t i = 0; i < block->count; ++i) {
        run_stmt(a, p, s, block->stmts[i]);
        if (!s->reached) {
            return;     // A check always stops the program here
        }
    }
    const ast_stmt* last = block->stmts[block->count - 1];
    switch (last->tag) {
        case s_IF: {
            const ast_expr* cond = last->param.items[0];
            copy_state(a, &a->temp, s);
            narrow(a, p, &a->temp, cond, true);
            push_edges(a, p, block, edge_true, &a->temp);
            narrow(a, p, s, cond, false);
            push_edges(a, p, block, edge_false, s);
            break;
        }
        case s_NEXT:
            run_next(a, p, block, last, s);
            break;
        case s_GOSUB:
            // After RETURN, it goes on from the variables that RETURN has
            push_edges(a, p, block, edge_call, s);
            break;
        case s_ON_GOSUB:
            // On after it also when the number is not among its lines
            push_edges(a, p, block, edge_call, s);
            push_edges(a, p, block, edge_resume, s);
            break;
        case s_RETURN: {
            // A FOR in the subroutine may have set its limit, and RETURN
            // took it away, so an earlier one of the same FOR may go on
            // with another limit: what NEXT knows of the limit is gone
            for (size_t i = 0; i < p->for_count; ++i) {
                if (p->fors[i].in_sub && p->fors[i].limit_slot != NO_PAIR) {
                    set_from(a, p, s, p->fors[i].limit_slot, not_whole(), NULL);
                }
            }
            // After the GOSUB that analyse_stack() found it may go back to,
            // or if the stack is not known, those that find_returns() found
            const ast_matches* m = last->analysis.matches;
            if (m && m->known) {
                for (size_t i = 0; i < m->count; ++i) {
                    const ast_basic_block* gosub = m->stmts[i]->analysis.block;
                    for (size_t e = 0; e < gosub->edge_count; ++e) {
                        if (gosub->edges[e].kind == edge_resume && gosub->edges[e].target) {
                            push(a, p, gosub->edges[e].target->index, s);
                        }
                    }
                }
                break;
            }
            for (size_t i = 0; i < p->blocks[k].return_count; ++i) {
                push(a, p, p->blocks[k].returns[i]->index, s);
            }
            break;
        }
        case s_RUN:
            // RUN clears the variables
            push_edges(a, p, block, edge_run, &a->zeros);
            break;
        case s_LOAD:
            // Any program of the complex starts with the variables
            for (size_t q = 0; q < a->count; ++q) {
                if (a->programs[q].prog->analysis.cfg.count > 0) {
                    push(a, &a->programs[q], 0, s);
                }
            }
            break;
        default:
            push_edges(a, p, block, edge_undefined, s);
            break;
    }
}


//-----------------------------------------------------------------------------
//  Setting up
//-----------------------------------------------------------------------------

// Add the DEF FN 'stmt' of the program 'user' to its list
static void collect_def(void* user, ast_stmt* stmt)
{
    void** pair = (void**)user;
    analysis* a = (analysis*)pair[0];
    program* p = (program*)pair[1];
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
    def->param = slot_of(p, fn->arguments.items[0]);
    def->body = stmt->param.items[1];
    def->context = new_state(a);
}


// Nothing is known about the numeric expression 'expr', as where it is never
// reached, until it is written
static void forget_expr(void* user, ast_expr* expr)
{
    (void)user;
    expr->analysis.in_bounds = false;
    expr->analysis.bounds_seen = false;
    if (expr->result == r_number && expr->tag != e_number) {
        expr->known.number.int_val = known_of(not_whole());
        expr->known.number.real = real_of(not_whole());
    }
}


static void forget_stmt(void* user, ast_stmt* stmt)
{
    for (size_t i = 0; i < stmt->param.count; ++i) {
        ast_visit_expr(stmt->param.items[i], NULL, forget_expr, user);
    }
}


// RETURN in the block 'r' of 'p' may go on at 'after'
static void add_return(program* p, size_t r, const ast_basic_block* after)
{
    block_info* b = &p->blocks[r];
    for (size_t i = 0; i < b->return_count; ++i) {
        if (b->returns[i] == after) {
            return;
        }
    }
    if (b->return_count == b->return_cap) {
        b->return_cap = b->return_cap ? b->return_cap * 2 : 4;
        b->returns = (const ast_basic_block**)xrealloc(
            (void*)b->returns, alloc_mul(b->return_cap, sizeof(ast_basic_block*)));
    }
    b->returns[b->return_count++] = after;
}


// Where each RETURN of 'p' may go on: after each GOSUB from whose
// subroutine it can be reached. From a subroutine, the search goes past
// GOSUB in it to after that GOSUB, as that one RETURN goes back there, and
// past NEXT to after any FOR. Without this, every RETURN would go back after
// every GOSUB, and values would flow around between subroutines
static void find_returns(program* p)
{
    const ast_cfg* cfg = &p->prog->analysis.cfg;
    bool* seen = xcalloc_array(bool, cfg->count + 1);
    size_t* todo = xmalloc_array(size_t, cfg->count + 1);
    for (size_t g = 0; g < cfg->count; ++g) {
        const ast_basic_block* gosub = cfg->blocks[g];
        const ast_stmt* call = gosub->stmts[gosub->count - 1];
        if (call->tag != s_GOSUB && call->tag != s_ON_GOSUB) {
            continue;
        }
        const ast_basic_block* after = NULL;
        for (size_t e = 0; e < gosub->edge_count; ++e) {
            if (gosub->edges[e].kind == edge_resume) {
                after = gosub->edges[e].target;
            }
        }
        if (!after) {
            continue;   // At the end of the program, RETURN ends it
        }
        memset(seen, 0, (cfg->count + 1) * sizeof(bool));
        size_t count = 0;
        for (size_t e = 0; e < gosub->edge_count; ++e) {
            const ast_basic_block* target = gosub->edges[e].target;
            if (gosub->edges[e].kind == edge_call && target && !seen[target->index]) {
                seen[target->index] = true;
                todo[count++] = target->index;
            }
        }
        while (count > 0) {
            size_t k = todo[--count];
            const ast_basic_block* block = cfg->blocks[k];
            const ast_stmt* last = block->stmts[block->count - 1];
            if (last->tag == s_RETURN) {
                add_return(p, k, after);
                continue;
            }
            bool nested = last->tag == s_GOSUB || last->tag == s_ON_GOSUB;
            for (size_t e = 0; e < block->edge_count; ++e) {
                const ast_edge* edge = &block->edges[e];
                // RUN clears the stack, so its RETURN goes nowhere
                if (!edge->target || edge->kind == edge_run || (nested && edge->kind == edge_call)
                        || seen[edge->target->index]) {
                    continue;
                }
                seen[edge->target->index] = true;
                todo[count++] = edge->target->index;
            }
            if (last->tag == s_NEXT) {
                for (size_t i = 0; i < p->for_count; ++i) {
                    const ast_basic_block* loop = p->fors[i].loop;
                    if (loop && !seen[loop->index]) {
                        seen[loop->index] = true;
                        todo[count++] = loop->index;
                    }
                }
            }
        }
    }
    xfree(todo);
    xfree(seen);
}


static size_t limit_slot_of(const program* p, const ast_stmt* stmt);


// The blocks, FOR and return points of 'p'
static void collect_blocks(analysis* a, program* p)
{
    const ast_cfg* cfg = &p->prog->analysis.cfg;
    if (!cfg->built) {
        panic("analyse_integers(): the program has no control flow graph");
    }
    p->blocks = xcalloc_array(block_info, cfg->count + 1);
    p->fors = xcalloc_array(for_loop, cfg->count + 1);
    for (size_t k = 0; k < cfg->count; ++k) {
        block_info* b = &p->blocks[k];
        b->in = new_state(a);
        b->next_in = new_state(a);
        b->dirty = false;
        b->lo_moves = xcalloc_array(int, a->slot_count + 1);
        b->hi_moves = xcalloc_array(int, a->slot_count + 1);
        const ast_basic_block* block = cfg->blocks[k];
        const ast_stmt* last = block->stmts[block->count - 1];
        if (last->tag == s_FOR) {
            // A FOR ends its block, and NEXT goes on in the next
            for_loop* f = &p->fors[p->for_count++];
            const ast_expr* var = last->param.items[0];
            f->block = k;
            f->slot = slot_of(p, var);
            f->integer = var->src.varref.type == v_integer;
            f->loop = NULL;
            for (size_t e = 0; e < block->edge_count; ++e) {
                if (block->edges[e].kind == edge_fall) {
                    f->loop = block->edges[e].target;
                }
            }
            f->reached = false;
            f->next_reached = false;
            f->limit_slot = limit_slot_of(p, last);
        }
    }
    find_returns(p);
    // Which FOR may be done in a subroutine: all that can be reached from
    // where a GOSUB goes
    bool* in_sub = xcalloc_array(bool, cfg->count + 1);
    size_t* todo = xmalloc_array(size_t, cfg->count + 1);
    size_t count = 0;
    for (size_t k = 0; k < cfg->count; ++k) {
        const ast_basic_block* block = cfg->blocks[k];
        for (size_t e = 0; e < block->edge_count; ++e) {
            const ast_basic_block* target = block->edges[e].target;
            if (block->edges[e].kind == edge_call && target && !in_sub[target->index]) {
                in_sub[target->index] = true;
                todo[count++] = target->index;
            }
        }
    }
    while (count > 0) {
        const ast_basic_block* block = cfg->blocks[todo[--count]];
        for (size_t e = 0; e < block->edge_count; ++e) {
            const ast_basic_block* target = block->edges[e].target;
            if (target && !in_sub[target->index]) {
                in_sub[target->index] = true;
                todo[count++] = target->index;
            }
        }
        // NEXT may go on in the loop of any FOR, as in find_returns()
        if (block->stmts[block->count - 1]->tag == s_NEXT) {
            for (size_t i = 0; i < p->for_count; ++i) {
                const ast_basic_block* loop = p->fors[i].loop;
                if (loop && !in_sub[loop->index]) {
                    in_sub[loop->index] = true;
                    todo[count++] = loop->index;
                }
            }
        }
    }
    for (size_t i = 0; i < p->for_count; ++i) {
        p->fors[i].in_sub = in_sub[p->fors[i].block];
    }
    xfree(todo);
    xfree(in_sub);
}


static void add_threshold(analysis* a, double value)
{
    if (!exact(value)) {
        return;
    }
    if (a->threshold_count == a->threshold_cap) {
        a->threshold_cap = a->threshold_cap ? a->threshold_cap * 2 : 64;
        a->thresholds = (double*)xrealloc(a->thresholds,
                                          alloc_mul(a->threshold_cap, sizeof(double)));
    }
    a->thresholds[a->threshold_count++] = value;
}


// A whole number in the program, and one off each way, as K<1000 makes 999
// the bound of K, is where widening stops
static void collect_threshold(void* user, ast_expr* expr)
{
    analysis* a = (analysis*)user;
    const ast_known_int* known = &expr->known.number.int_val;
    if (expr->tag == e_number && known->good && known->got_value) {
        add_threshold(a, (double)known->value - 1);
        add_threshold(a, (double)known->value);
        add_threshold(a, (double)known->value + 1);
    }
}


static void collect_thresholds(void* user, ast_stmt* stmt)
{
    for (size_t i = 0; i < stmt->param.count; ++i) {
        ast_visit_expr(stmt->param.items[i], collect_threshold, NULL, user);
    }
}


// The search for pairs: the analysis, the program, and which slots are
// parameters of DEF FN, which FN sets without its pairs
typedef struct {
    analysis*       a;
    const program*  p;
    bool*           is_param;
} pair_search;


static void collect_param(void* user, ast_stmt* stmt)
{
    pair_search* search = (pair_search*)user;
    if (stmt->tag == s_DEF) {
        const ast_expr* fn = stmt->param.items[0];
        if (fn->arguments.count > 0) {
            search->is_param[slot_of(search->p, fn->arguments.items[0])] = true;
        }
    }
}


static void add_pair(pair_search* search, size_t x, size_t y)
{
    analysis* a = search->a;
    bool negated;
    if (x == y || search->is_param[x] || search->is_param[y] || a->pair_count == MAX_PAIRS
            || find_pair(a, x, y, &negated) != NO_PAIR) {
        return;
    }
    a->pairs[a->pair_count].x = x;
    a->pairs[a->pair_count].y = y;
    ++a->pair_count;
}


// The pairs of 'expr': X+C1 compared to Y+C2, X-Y and X+Y
static void collect_pair(void* user, ast_expr* expr)
{
    pair_search* search = (pair_search*)user;
    const program* p = search->p;
    const ast_expr* const* arg = (const ast_expr* const*)expr->arguments.items;
    size_t x, y;
    double c;
    if (is_comparison(expr->tag) && arg[0]->result == r_number
            && var_plus_constant(p, arg[0], &x, &c) && var_plus_constant(p, arg[1], &y, &c)) {
        add_pair(search, x, y);
    } else if ((expr->tag == e_sub || expr->tag == e_add) && is_scalar(arg[0])
               && is_scalar(arg[1])) {
        add_pair(search, slot_of(p, arg[0]), slot_of(p, arg[1]));
    }
}


// The slot of the limit of the FOR 'stmt' of 'p', NO_PAIR if none
static size_t limit_slot_of(const program* p, const ast_stmt* stmt)
{
    for (size_t i = 0; i < p->limit_count; ++i) {
        if (p->limit_fors[i] == stmt) {
            return p->limit_slots[i];
        }
    }
    return NO_PAIR;
}


// The slots of the variables that 'expr' adds and subtracts, as N and I
// of N-I+1, in 'slots', at most 'max'. Returns how many
static size_t added_vars(const program* p, const ast_expr* expr, size_t* slots, size_t max)
{
    const ast_expr* const* arg = (const ast_expr* const*)expr->arguments.items;
    switch (expr->tag) {
        case e_varref:
            if (is_scalar(expr) && max > 0) {
                slots[0] = slot_of(p, expr);
                return 1;
            }
            return 0;
        case e_unary_plus:
        case e_unary_minus:
            return added_vars(p, arg[0], slots, max);
        case e_add:
        case e_sub: {
            size_t n = added_vars(p, arg[0], slots, max);
            return n + added_vars(p, arg[1], slots + n, max - n);
        }
        default:
            return 0;
    }
}


#define MAX_LIMIT_VARS  4


// A FOR with a limit of variables, as Y+C or N-I, gets a slot of the limit
static void collect_limit(void* user, ast_stmt* stmt)
{
    pair_search* search = (pair_search*)user;
    program* p = (program*)search->p;
    size_t vars[MAX_LIMIT_VARS];
    if (stmt->tag != s_FOR || !is_scalar(stmt->param.items[0])
            || added_vars(p, stmt->param.items[2], vars, MAX_LIMIT_VARS) == 0) {
        return;
    }
    p->limit_fors = (const ast_stmt**)xrealloc((void*)p->limit_fors,
                                               alloc_mul(p->limit_count + 1, sizeof(ast_stmt*)));
    p->limit_slots = (size_t*)xrealloc(p->limit_slots,
                                       alloc_mul(p->limit_count + 1, sizeof(size_t)));
    p->limit_fors[p->limit_count] = stmt;
    p->limit_slots[p->limit_count] = search->a->slot_count++;
    ++p->limit_count;
}


static void collect_pairs(void* user, ast_stmt* stmt)
{
    pair_search* search = (pair_search*)user;
    size_t limit = limit_slot_of(search->p, stmt);
    if (limit != NO_PAIR) {
        // The variable and its limit, then the limit and each variable of it
        size_t vars[MAX_LIMIT_VARS];
        size_t n = added_vars(search->p, stmt->param.items[2], vars, MAX_LIMIT_VARS);
        add_pair(search, slot_of(search->p, stmt->param.items[0]), limit);
        for (size_t i = 0; i < n; ++i) {
            add_pair(search, limit, vars[i]);
        }
    }
    for (size_t i = 0; i < stmt->param.count; ++i) {
        ast_visit_expr(stmt->param.items[i], collect_pair, NULL, user);
    }
}


static int compare_doubles(const void* x, const void* y)
{
    double a = *(const double*)x;
    double b = *(const double*)y;
    return (a > b) - (a < b);
}


static bool is_numeric(varref_type type)
{
    return type == v_float || type == v_integer || type == v_float_array
        || type == v_integer_array;
}


//-----------------------------------------------------------------------------
//  The analysis
//-----------------------------------------------------------------------------

// Widening: from the start of the first program, every block is computed
// until nothing changes, with bounds that keep moving widened to none
static void widen_all(analysis* a)
{
    a->phase = widening;
    if (a->count > 0 && a->programs[0].prog->analysis.cfg.count > 0) {
        push(a, &a->programs[0], 0, &a->zeros);
    }
    bool any;
    do {
        any = false;
        for (size_t q = 0; q < a->count; ++q) {
            program* p = &a->programs[q];
            size_t count = p->prog->analysis.cfg.count;
            for (size_t k = 0; k < count; ++k) {
                if (!p->blocks[k].dirty) {
                    continue;
                }
                p->blocks[k].dirty = false;
                any = true;
                a->changed = false;
                run_block(a, p, k);
                if (a->changed) {
                    // A FOR changed, which its NEXT use
                    for (size_t i = 0; i < count; ++i) {
                        p->blocks[i].dirty = p->blocks[i].in.reached;
                    }
                }
            }
        }
    } while (any);
}


// Narrowing: rounds that compute every block again from the start of the
// blocks before it, without widening, which gives back the bounds of
// conditions. Each round keeps the results right
static void narrow_all(analysis* a)
{
    a->phase = narrowing;
    for (int round = 0; round < NARROW_ROUNDS; ++round) {
        for (size_t q = 0; q < a->count; ++q) {
            program* p = &a->programs[q];
            for (size_t k = 0; k < p->prog->analysis.cfg.count; ++k) {
                p->blocks[k].next_in.reached = false;
            }
            for (size_t i = 0; i < p->for_count; ++i) {
                p->fors[i].next_reached = false;
            }
        }
        if (a->count > 0 && a->programs[0].prog->analysis.cfg.count > 0) {
            push(a, &a->programs[0], 0, &a->zeros);
        }
        for (size_t q = 0; q < a->count; ++q) {
            program* p = &a->programs[q];
            for (size_t k = 0; k < p->prog->analysis.cfg.count; ++k) {
                run_block(a, p, k);
            }
        }
        bool changed = false;
        for (size_t q = 0; q < a->count; ++q) {
            program* p = &a->programs[q];
            for (size_t k = 0; k < p->prog->analysis.cfg.count; ++k) {
                block_info* b = &p->blocks[k];
                changed = changed || !same_state(a, &b->in, &b->next_in);
                state swap = b->in;
                b->in = b->next_in;
                b->next_in = swap;
            }
            for (size_t i = 0; i < p->for_count; ++i) {
                for_loop* f = &p->fors[i];
                changed = changed || f->reached != f->next_reached
                          || (f->reached && (!same_range(f->limit, f->next_limit)
                                             || !same_range(f->step, f->next_step)));
                f->reached = f->next_reached;
                f->limit = f->next_limit;
                f->step = f->next_step;
            }
        }
        if (!changed) {
            break;
        }
    }
}


// Writing: what is known about each expression where it is reached, and
// about each variable from all the values it takes
static void write_all(analysis* a)
{
    a->phase = writing;
    a->recording = true;
    copy_state(a, &a->summary, &a->zeros);
    for (size_t q = 0; q < a->count; ++q) {
        ast_visit_stmts(a->programs[q].prog, forget_stmt, NULL);
    }
    for (size_t q = 0; q < a->count; ++q) {
        program* p = &a->programs[q];
        for (size_t k = 0; k < p->prog->analysis.cfg.count; ++k) {
            run_block(a, p, k);
        }
    }
    // The bodies of DEF FN, from all their calls, which are known now, also
    // those in other bodies
    a->recording = false;
    for (size_t q = 0; q < a->count; ++q) {
        program* p = &a->programs[q];
        for (size_t i = 0; i < p->def_count; ++i) {
            if (p->defs[i].context.reached) {
                write_expr(a, p, &p->defs[i].context, p->defs[i].body);
            }
        }
    }
    for (size_t q = 0; q < a->count; ++q) {
        program* p = &a->programs[q];
        for (ast_symbol* symbol = p->prog->analysis.symbols.first; symbol;
             symbol = symbol->next) {
            if (is_numeric(symbol->type)) {
                symbol->known = known_of(a->summary.values[p->slot_of[symbol->index]]);
            }
        }
    }
}


void analyse_integers(ast_prog* const* progs, size_t count)
{
    analysis a;
    memset(&a, 0, sizeof a);
    a.count = count;
    a.programs = xcalloc_array(program, count + 1);

    // The slots, one for each key in all the programs
    symtab keys;
    symtab_init(&keys);
    for (size_t k = 0; k < count; ++k) {
        program* p = &a.programs[k];
        p->prog = progs[k];
        const ast_symbol_table* symbols = &progs[k]->analysis.symbols;
        p->slot_of = xmalloc_array(size_t, symbols->count + 1);
        for (const ast_symbol* symbol = symbols->first; symbol; symbol = symbol->next) {
            void** value = symtab_find_or_insert(&keys, symbol->key);
            if (!*value) {
                *value = (void*)(uintptr_t)(++a.slot_count);
            }
            p->slot_of[symbol->index] = (size_t)(uintptr_t)*value - 1;
        }
    }
    symtab_free(&keys);

    // The shapes of arrays: for each key of an array with the same number
    // of indices in all the programs, after the slots of the variables.
    // First the number for each key, plus 1, or SIZE_MAX if they differ
    symtab ranks;
    symtab_init(&ranks);
    for (size_t k = 0; k < count; ++k) {
        const ast_symbol_table* symbols = &progs[k]->analysis.symbols;
        for (const ast_symbol* symbol = symbols->first; symbol; symbol = symbol->next) {
            if (!ast_is_array(symbol->type) || symbol->dimensions == 0) {
                continue;
            }
            void** value = symtab_find_or_insert(&ranks, symbol->key);
            size_t rank = symbol->dimensions + 1;
            if (!*value) {
                *value = (void*)(uintptr_t)rank;
            } else if ((size_t)(uintptr_t)*value != rank) {
                *value = (void*)(uintptr_t)SIZE_MAX;
            }
        }
    }
    symtab bases;
    symtab_init(&bases);
    size_t first_shape = a.slot_count;
    for (size_t k = 0; k < count; ++k) {
        program* p = &a.programs[k];
        const ast_symbol_table* symbols = &progs[k]->analysis.symbols;
        p->shape_of = xmalloc_array(size_t, symbols->count + 1);
        for (const ast_symbol* symbol = symbols->first; symbol; symbol = symbol->next) {
            p->shape_of[symbol->index] = NO_SHAPE;
            if (!ast_is_array(symbol->type) || symbol->dimensions == 0) {
                continue;
            }
            void** rank = symtab_find_or_insert(&ranks, symbol->key);
            if ((size_t)(uintptr_t)*rank == SIZE_MAX) {
                continue;
            }
            void** base = symtab_find_or_insert(&bases, symbol->key);
            if (!*base) {
                *base = (void*)(uintptr_t)(a.slot_count + 1);
                a.slot_count += symbol->dimensions + 1;
            }
            p->shape_of[symbol->index] = (size_t)(uintptr_t)*base - 1;
        }
    }
    symtab_free(&bases);

    // The limits of FOR, then the pairs, of variables that are not
    // parameters
    a.first_limit = a.slot_count;
    for (size_t k = 0; k < count; ++k) {
        pair_search search = { &a, &a.programs[k], NULL };
        ast_visit_stmts(progs[k], collect_limit, &search);
    }
    bool* is_param = xcalloc_array(bool, a.slot_count + 1);
    for (size_t k = 0; k < count; ++k) {
        pair_search search = { &a, &a.programs[k], is_param };
        ast_visit_stmts(progs[k], collect_param, &search);
    }
    for (size_t k = 0; k < count; ++k) {
        pair_search search = { &a, &a.programs[k], is_param };
        ast_visit_stmts(progs[k], collect_pairs, &search);
    }
    xfree(is_param);
    a.first_pair = a.slot_count;
    a.first_sum = a.first_pair + a.pair_count;
    a.slot_count += 2 * a.pair_count;

    a.zeros = new_state(&a);
    a.zeros.reached = true;
    for (size_t i = 0; i < a.slot_count; ++i) {
        // A bound of an array is that of its first use; whether it exists,
        // 0, as are the variables and their differences
        bool bound = i >= first_shape && i < a.first_limit;
        a.zeros.values[i] = whole(bound ? IMPLICIT_BOUND : 0, bound ? IMPLICIT_BOUND : 0);
    }
    for (size_t k = 0; k < count; ++k) {
        program* p = &a.programs[k];
        const ast_symbol_table* symbols = &progs[k]->analysis.symbols;
        for (const ast_symbol* symbol = symbols->first; symbol; symbol = symbol->next) {
            if (p->shape_of[symbol->index] != NO_SHAPE) {
                a.zeros.values[p->shape_of[symbol->index]] = whole(0, 0);
            }
        }
    }
    symtab_free(&ranks);
    a.summary = new_state(&a);
    a.work = new_state(&a);
    a.temp = new_state(&a);
    a.done = new_state(&a);
    a.edge = new_state(&a);
    for (size_t k = 0; k < count; ++k) {
        void* pair[2] = { &a, &a.programs[k] };
        ast_visit_stmts(progs[k], collect_def, pair);
        collect_blocks(&a, &a.programs[k]);
    }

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
            range r = literal(&item->number);
            a.data = any_data ? join(a.data, r) : r;
            any_data = true;
            // A whole number of DATA is a threshold, as READ N gives a
            // limit of FOR such as N: else a loop of FOR in a loop, which
            // keeps its variable, keeps it widened to no bound
            if (r.whole && r.lo == r.hi) {
                add_threshold(&a, r.lo - 1);
                add_threshold(&a, r.lo);
                add_threshold(&a, r.lo + 1);
            }
        }
    }

    // The thresholds of widening, and 0, where variables start
    add_threshold(&a, 0);
    for (size_t k = 0; k < count; ++k) {
        ast_visit_stmts(progs[k], collect_thresholds, &a);
    }
    if (a.threshold_count > 0) {
        qsort(a.thresholds, a.threshold_count, sizeof(double), compare_doubles);
    }

    widen_all(&a);
    narrow_all(&a);
    write_all(&a);

    for (size_t k = 0; k < count; ++k) {
        program* p = &a.programs[k];
        for (size_t i = 0; i < p->def_count; ++i) {
            xfree(p->defs[i].context.values);
        }
        for (size_t i = 0; i < p->prog->analysis.cfg.count; ++i) {
            xfree(p->blocks[i].in.values);
            xfree(p->blocks[i].next_in.values);
            xfree(p->blocks[i].lo_moves);
            xfree(p->blocks[i].hi_moves);
        }
        xfree(p->slot_of);
        xfree(p->shape_of);
        xfree((void*)p->limit_fors);
        xfree(p->limit_slots);
        xfree(p->defs);
        for (size_t i = 0; i < p->prog->analysis.cfg.count; ++i) {
            xfree((void*)p->blocks[i].returns);
        }
        xfree(p->blocks);
        xfree(p->fors);
    }
    xfree(a.programs);
    xfree(a.zeros.values);
    xfree(a.summary.values);
    xfree(a.work.values);
    xfree(a.temp.values);
    xfree(a.done.values);
    xfree(a.edge.values);
    xfree(a.thresholds);
}
