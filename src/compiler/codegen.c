#include <compiler/codegen.h>
#include <compiler/init.h>
#include <analysis.h>
#include <ast.h>
#include <common.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


// Marks a line of the program in the code of the blocks. Control characters
// are never written as they are in the code, so it cannot be mistaken
#define LINE_MARK '\x01'


// The most calls of RND and FN in a statement that put_calls() computes
// first, in the order of BASIC
#define MAX_CALLS 64


// What generate_c() works on
typedef struct {
    const ast_prog* prog;
    const ast_cfg*  cfg;
    ostream         out;
    bool*           labelled;   // For each block: it gets a label
    bool            end_used;   // The label b_end is jumped to
    bool            end_point;  // The dispatch may go to the end
    bool            dispatch;   // The program has a dispatch
    bool            clr_used;   // b_clr() is called, by CLR or RUN
    bool            list_used;  // The lines are in b_listing, for LIST
    bool            open_used;  // OPEN, LOAD to memory, SYS or USR is used, so
                                // the disks are set up
    size_t          embedded[8];    // The files of the embedded disk of
                                    // each device from 8 to 15, if any
    bool            save_used;  // SAVE or VERIFY: b_program holds the program
    bool            truth_used; // b_true holds a condition, see put_if()
    bool            value_used; // b_value holds a number, see put_on()
    bool            unchecked;  // + - * are written without a check, in a
                                // chain that put_chain() checks at its end
    const ast_expr* chained;    // The value of LET that put_chain() has in
                                // b_chain, written as that
    const ast_symbol* arg_count;    // --args: NAME%, if the program uses it
    const ast_symbol* arg_strings;  // --args: NAME$(), if the program uses it
    const char*     ind;        // Indentation of the code: deeper in a block
                                // of temporaries
    const char*     sfx;        // In the names of what belongs to the program,
                                // as b_data$Z: "" for one program alone, its
                                // number in a program complex
    const codegen_options* complex; // The options of a program complex, with
                                    // where its LOADs go; NULL for one alone
    bool            locals;     // Numbers that only main() uses are local to
                                // it, see is_local(); set after first_pass()
    const ast_expr* calls[MAX_CALLS];   // Calls computed first, in b_n1 on,
    size_t          call_count;         // see put_calls()
} generator;


//=============================================================================
//  Errors
//=============================================================================

// Begin an error at 'pos' in 'line', which the caller writes with
// msg_print() and ends with end_error()
static void begin_error(const generator* g, const ast_line* line, size_t pos)
{
    location loc = { ast_prog_file(g->prog), line->lineno };
    msg_begin(msg_class_error, &loc);
    msg_prog_line(line->source, pos);
}


// Report the error, which does not return
NORETURN static void end_error(void)
{
    msg_report();
    panic("msg_report() returned after an error");
}


// Stop: the compiler cannot translate 'expr' yet
NORETURN static void unsupported_expr(const generator* g, const ast_expr* expr)
{
    begin_error(g, expr->line, expr->source_pos);
    msg_print("$Z is not supported by the compiler yet", ast_expr_name(expr->tag));
    end_error();
}


// Stop: the compiler cannot translate 'stmt' yet
NORETURN static void unsupported_stmt(const generator* g, const ast_stmt* stmt)
{
    begin_error(g, stmt->line, stmt->source_pos);
    msg_print("$Z is not supported by the compiler yet", ast_stmt_name(stmt->tag));
    end_error();
}


//=============================================================================
//  Expressions
//=============================================================================

static void put_expr(generator* g, const ast_expr* expr);


// A call of 'function' for the array of 'expr', an e_varref with indices,
// with an array of the indices, or of the bounds in DIM, and the line. An
// array whose uses have different numbers of indices can be right on the
// C64, with CLR in between, but the compiler cannot handle it yet
static bool int_expr(const ast_expr* expr);
static void put_int_expr(generator* g, const ast_expr* expr);


// A pointer to the element of 'expr', an e_varref with indices, of the
// array 'prefix' and its name, where the analysis found that the array
// exists and every index is within its bounds: no check, and the offset
// computed here, row by row, as the runtime has the elements. An index that
// is not a C integer is rounded down by the conversion, as the runtime does
static void put_element_within(generator* g, const ast_expr* expr, const char* prefix)
{
    varref_type type = expr->src.varref.type;
    char_range name = expr->analysis.symbol->normalized->text;
    size_t count = expr->arguments.count;
    oprint(&g->out, "(($Z*)$Z$R.data + ", type == v_string_array ? "bstring"
                                          : type == v_integer_array ? "integer" : "floating",
           prefix, name);
    for (size_t i = 1; i < count; ++i) {
        oputc(&g->out, '(');
    }
    for (size_t i = 0; i < count; ++i) {
        const ast_expr* index = expr->arguments.items[i];
        if (i > 0) {
            oprint(&g->out, " * $Z$R.sizes[$N] + ", prefix, name, i);
        }
        oputz(&g->out, "(size_t)(");
        if (int_expr(index)) {
            put_int_expr(g, index);
        } else {
            put_expr(g, index);
        }
        oputz(&g->out, i > 0 ? "))" : ")");
    }
    oputc(&g->out, ')');
}


static void put_array_call(generator* g, const ast_expr* expr, const char* function)
{
    const ast_symbol* symbol = expr->analysis.symbol;
    varref_type type = expr->src.varref.type;
    if ((type != v_float_array && type != v_integer_array && type != v_string_array)
        || !symbol) {
        unsupported_expr(g, expr);
    }
    if (expr->arguments.count != symbol->dimensions) {
        begin_error(g, expr->line, expr->source_pos);
        msg_print("$R() with $N indices here, but $N in line $L, is not supported by the "
                  "compiler yet", expr->src.varref.used_name->text, expr->arguments.count,
                  symbol->dimensions, symbol->first_use->line->lineno);
        end_error();
    }
    // An element of one or two dimensions has its own function, with the
    // indices as arguments, which is faster
    const char* prefix = type == v_string_array ? "b_as_" : type == v_integer_array ? "b_ai_"
                                                                                  : "b_a_";
    size_t count = expr->arguments.count;
    if (strcmp(function, "rt_dim") != 0 && expr->analysis.in_bounds) {
        put_element_within(g, expr, prefix);
        return;
    }
    bool element = strcmp(function, "rt_dim") != 0 && (count == 1 || count == 2);
    // Indices that are all C integers are passed as such: "i" after the name
    bool ints = element;
    for (size_t i = 0; i < count; ++i) {
        ints = ints && int_expr(expr->arguments.items[i]);
    }
    if (element) {
        oprint(&g->out, "$Z$Z$N(&$Z$R, ", function, ints ? "i" : "", count, prefix,
               symbol->normalized->text);
    } else {
        oprint(&g->out, "$Z(&$Z$R, (const floating[]){", function, prefix,
               symbol->normalized->text);
    }
    for (size_t i = 0; i < count; ++i) {
        if (i > 0) {
            oputz(&g->out, ", ");
        }
        if (ints) {
            put_int_expr(g, expr->arguments.items[i]);
        } else {
            put_expr(g, expr->arguments.items[i]);
        }
    }
    oprint(&g->out, element ? ", $L)" : "}, $L)", expr->line->lineno);
}


// A pointer to the element of 'expr', an e_varref with indices
static void put_element(generator* g, const ast_expr* expr)
{
    put_array_call(g, expr, "rt_elem");
}


// Whether 'known' is whole numbers with both bounds, as analyse_integers()
// finds them: computed in C integers, they give exactly what doubles give
static bool bounded(const ast_known_int* known)
{
    return known->good && known->min_value != INTEGER_MIN && known->max_value != INTEGER_MAX;
}


// Whether the numeric variable of 'symbol', not an array, only holds whole
// numbers with bounds, so it is a C integer: 'integer', but still b_f_
static bool whole_var(const ast_symbol* symbol)
{
    return symbol && symbol->type == v_float && bounded(&symbol->known);
}


static bool int_expr(const ast_expr* expr);


// Whether the divisor of the division 'expr' is never 0, as the analysis
// found
static bool nonzero_divisor(const ast_expr* expr)
{
    const ast_known_int* divisor = &expr->arguments.items[1]->known.number.int_val;
    return divisor->good && (divisor->min_value > 0 || divisor->max_value < 0);
}


// Whether 'expr' is A/B of A and B computed in integers, with B never 0.
// Then INT(A/B) is exactly A divided by B rounded down, and A/B=INT(A/B)
// is whether B goes up in A: within 2^53, the rounding of A/B in doubles is
// less than 1/B, the least distance of A/B from a whole number when B does
// not go up in A
static bool int_quotient(const ast_expr* expr)
{
    return expr->tag == e_div && int_expr(expr->arguments.items[0])
           && int_expr(expr->arguments.items[1]) && nonzero_divisor(expr);
}


// Whether 'expr' can be computed in C integers with the same result as in
// doubles: its value and those below it are whole numbers with bounds,
// within 2^53, of literals, integer variables and + - *
static bool int_expr(const ast_expr* expr)
{
    if (expr->result != r_number || !bounded(&expr->known.number.int_val)) {
        return false;
    }
    switch (expr->tag) {
        case e_number:
            return true;
        case e_varref:
            // An element of an array of integers is a C integer too
            return expr->src.varref.type == v_integer_array
                   || (expr->arguments.count == 0
                       && (expr->src.varref.type == v_integer
                           || whole_var(expr->analysis.symbol)));
        case e_unary_plus:
        case e_unary_minus:
            return int_expr(expr->arguments.items[0]);
        case e_add:
        case e_sub:
        case e_mul:
            return int_expr(expr->arguments.items[0]) && int_expr(expr->arguments.items[1]);
        case e_INT:
            return int_expr(expr->arguments.items[0]) || int_quotient(expr->arguments.items[0]);
        default:
            return false;
    }
}


static void put_var_name(generator* g, const ast_expr* expr);
static void put_clr_call(generator* g);


// 'expr', for which int_expr() is true, as a C expression of type integer.
// No operation can overflow, as every result is within 2^53
static void put_int_expr(generator* g, const ast_expr* expr)
{
    const ast_expr* const* arg = (const ast_expr* const*)expr->arguments.items;
    switch (expr->tag) {
        case e_number:
            oprint(&g->out, "$I", expr->known.number.int_val.value);
            break;
        case e_varref:
            if (expr->arguments.count > 0) {
                oputz(&g->out, "(*");
                put_array_call(g, expr, "rt_ielem");
                oputc(&g->out, ')');
            } else {
                put_var_name(g, expr);
            }
            break;
        case e_unary_plus:
            put_int_expr(g, arg[0]);
            break;
        case e_unary_minus:
            oputz(&g->out, "(-");
            put_int_expr(g, arg[0]);
            oputc(&g->out, ')');
            break;
        case e_INT:
            if (int_quotient(arg[0])) {
                // Rounded down; C rounds towards 0, which is the same when
                // both are not negative
                const ast_expr* const* q = (const ast_expr* const*)arg[0]->arguments.items;
                bool plain = q[0]->known.number.int_val.min_value >= 0
                             && q[1]->known.number.int_val.min_value > 0;
                oputz(&g->out, plain ? "(" : "rt_floor_div(");
                put_int_expr(g, q[0]);
                oputz(&g->out, plain ? " / " : ", ");
                put_int_expr(g, q[1]);
                oputc(&g->out, ')');
            } else {
                put_int_expr(g, arg[0]);
            }
            break;
        default:
            // A literal on the left is cast, so the operation is in 64 bits
            oputz(&g->out, arg[0]->tag == e_number ? "((integer)" : "(");
            put_int_expr(g, arg[0]);
            oprint(&g->out, " $Z ", expr->tag == e_add ? "+" : expr->tag == e_sub ? "-" : "*");
            put_int_expr(g, arg[1]);
            oputc(&g->out, ')');
            break;
    }
}


// The name of the simple numeric variable of 'expr', an e_varref: b_f_ for
// floating point, b_i_ for an integer
static void put_var_name(generator* g, const ast_expr* expr)
{
    const ast_symbol* symbol = expr->analysis.symbol;
    varref_type type = expr->src.varref.type;
    if ((type != v_float && type != v_integer) || !symbol) {
        unsupported_expr(g, expr);
    }
    oprint(&g->out, "$Z$R", type == v_integer ? "b_i_" : "b_f_", symbol->normalized->text);
}


// The value of the numeric variable of 'expr', an e_varref: a simple
// variable or an element of an array. An integer is used as a floating point
// number, as on the C64
static void put_variable(generator* g, const ast_expr* expr)
{
    varref_type type = expr->src.varref.type;
    if (type == v_integer_array) {
        oputz(&g->out, "(floating)(*");
        put_array_call(g, expr, "rt_ielem");
        oputc(&g->out, ')');
    } else if (expr->arguments.count > 0) {
        oputz(&g->out, "(*");
        put_element(g, expr);
        oputc(&g->out, ')');
    } else if (type == v_integer || whole_var(expr->analysis.symbol)) {
        oputz(&g->out, "(floating)");
        put_var_name(g, expr);
    } else {
        put_var_name(g, expr);
    }
}


//=============================================================================
//  Strings
//=============================================================================

// A string is a bstring. A function returning one gives a new reference,
// which must be released, so such an expression is computed into a
// temporary, b_t1 and on, before the C statement that uses it, and
// released after it, in a block of its own. Variables, elements of arrays
// and literals are borrowed and need none. Programs without strings get
// no blocks


// Whether 'expr' gives a new string, which needs a temporary
static bool is_owned(const ast_expr* expr)
{
    return expr->result == r_string && expr->tag != e_string && expr->tag != e_varref
           && expr->tag != e_unary_plus;
}


// Whether 'expr' or any part of it needs a temporary
static bool needs_temps(const ast_expr* expr)
{
    if (is_owned(expr)) {
        return true;
    }
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        if (needs_temps(expr->arguments.items[i])) {
            return true;
        }
    }
    return false;
}


// The number of the temporary of 'expr', 0 if it has none
static size_t temp_of(const ast_expr* expr)
{
    for (size_t i = 0; i < compiler.codegen.temp_count; ++i) {
        if (compiler.codegen.temps[i] == expr) {
            return i + 1;
        }
    }
    return 0;
}


// Add 'expr' to the list in 'items', returning its number from 1
static size_t add_expr(const ast_expr*** items, size_t* count, size_t* cap,
                       const ast_expr* expr)
{
    if (*count == *cap) {
        *cap = *cap == 0 ? 16 : *cap * 2;
        *items = (const ast_expr**)xrealloc((void*)*items,
                                            alloc_mul(*cap, sizeof(const ast_expr*)));
    }
    (*items)[(*count)++] = expr;
    return *count;
}


// The number of the constant of the string literal 'expr', from 1. The
// blocks are written twice, so a literal may already have one
static size_t constant_of(const ast_expr* expr)
{
    for (size_t i = 0; i < compiler.codegen.constant_count; ++i) {
        if (compiler.codegen.constants[i] == expr) {
            return i + 1;
        }
    }
    return add_expr(&compiler.codegen.constants, &compiler.codegen.constant_count,
                    &compiler.codegen.constant_cap, expr);
}


// The text of a string literal, with the control codes written in braces,
// such as {CLR}, translated to their characters; an unknown one is left as
// it is. The result lives until the next call
static char_range literal_text(char_range source)
{
    char_buffer* out = &compiler.codegen.literal;
    cbuf_clear(out);
    for (size_t i = 0; i < source.len; ++i) {
        codepoint code;
        size_t len = source.str[i] == '{'
            ? petscii_control_parse(&code, range_n(source.str + i, source.len - i))
            : 0;
        if (len > 0) {
            char utf8[4];
            cbuf_putn(out, utf8, utf8_encode(utf8, code));
            i += len - 1;
        } else {
            cbuf_putc(out, source.str[i]);
        }
    }
    return cbuf_getr(out);
}


// A borrowed string: a temporary, a constant, a variable or an element
static void put_sexpr(generator* g, const ast_expr* expr)
{
    size_t temp = temp_of(expr);
    if (temp > 0) {
        oprint(&g->out, "b_t$N", temp);
        return;
    }
    switch (expr->tag) {
        case e_string:
            oprint(&g->out, "b_c$Z_$N", g->sfx, constant_of(expr));
            break;
        case e_varref:
            if (expr->arguments.count > 0) {
                oputz(&g->out, "(*");
                put_array_call(g, expr, "rt_selem");
                oputc(&g->out, ')');
            } else if (expr->src.varref.type == v_string && expr->analysis.symbol) {
                oprint(&g->out, "b_s_$R", expr->analysis.symbol->normalized->text);
            } else {
                unsupported_expr(g, expr);
            }
            break;
        case e_unary_plus:
            put_sexpr(g, expr->arguments.items[0]);
            break;
        default:
            panic("put_sexpr(): a string expression without a temporary");
    }
}


// The call that computes 'expr', which gives a new string
static void put_owned(generator* g, const ast_expr* expr)
{
    const ast_expr* const* arg = (const ast_expr* const*)expr->arguments.items;
    line_number line = expr->line->lineno;
    switch (expr->tag) {
        case e_concat:
            oputz(&g->out, "bstr_concat(");
            put_sexpr(g, arg[0]);
            oputz(&g->out, ", ");
            put_sexpr(g, arg[1]);
            oputc(&g->out, ')');
            break;
        case e_CHR_dollar:
            oputz(&g->out, "rt_chr(");
            put_expr(g, arg[0]);
            oprint(&g->out, ", $L)", line);
            break;
        case e_TI_dollar:
            oputz(&g->out, "clock_hms()");
            break;
        case e_ENV_dollar:
            oputz(&g->out, "rt_env(");
            put_sexpr(g, arg[0]);
            oputc(&g->out, ')');
            break;
        case e_STR_dollar:
            oputz(&g->out, "bstr_str(");
            put_expr(g, arg[0]);
            oputc(&g->out, ')');
            break;
        case e_LEFT_dollar:
        case e_RIGHT_dollar:
            oprint(&g->out, "$Z(", expr->tag == e_LEFT_dollar ? "rt_left" : "rt_right");
            put_sexpr(g, arg[0]);
            oputz(&g->out, ", ");
            put_expr(g, arg[1]);
            oprint(&g->out, ", $L)", line);
            break;
        case e_MID_dollar:
            oputz(&g->out, "rt_mid(");
            put_sexpr(g, arg[0]);
            oputz(&g->out, ", ");
            put_expr(g, arg[1]);
            if (expr->arguments.count > 2) {
                oputz(&g->out, ", ");
                put_expr(g, arg[2]);
                oprint(&g->out, ", 0, $L)", line);
            } else {
                oprint(&g->out, ", 0.0, 1, $L)", line);
            }
            break;
        default:
            unsupported_expr(g, expr);
    }
}


// Compute the temporaries of 'expr' and its parts, those of the parts
// first, as they are used by it
static void hoist(generator* g, const ast_expr* expr)
{
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        hoist(g, expr->arguments.items[i]);
    }
    if (is_owned(expr)) {
        size_t temp = add_expr(&compiler.codegen.temps, &compiler.codegen.temp_count,
                               &compiler.codegen.temp_cap, expr);
        oprint(&g->out, "$Zbstring b_t$N = ", g->ind, temp);
        put_owned(g, expr);
        oputz(&g->out, ";\n");
    }
}


// Release the temporaries, but the one taken, and forget them
static void release_temps(generator* g)
{
    for (size_t i = 0; i < compiler.codegen.temp_count; ++i) {
        if (i + 1 != compiler.codegen.taken) {
            oprint(&g->out, "$Zbstr_release(b_t$N);\n", g->ind, i + 1);
        }
    }
    compiler.codegen.temp_count = 0;
    compiler.codegen.taken = 0;
}


// Begin a C statement that uses the 'count' expressions in 'exprs': if any
// needs temporaries, open a block and compute them. Returns whether it did,
// for close_temps()
static bool open_temps(generator* g, const ast_expr* const* exprs, size_t count)
{
    bool needed = false;
    for (size_t i = 0; i < count && !needed; ++i) {
        needed = exprs[i] && needs_temps(exprs[i]);
    }
    if (!needed) {
        return false;
    }
    oputz(&g->out, "    {\n");
    g->ind = "        ";
    for (size_t i = 0; i < count; ++i) {
        if (exprs[i]) {
            hoist(g, exprs[i]);
        }
    }
    return true;
}


// End what open_temps() began, if it opened a block
static void close_temps(generator* g, bool opened)
{
    if (opened) {
        release_temps(g);
        oputz(&g->out, "    }\n");
        g->ind = "    ";
    }
}


// A floating point constant, as C reads it back exactly
static void put_number(generator* g, floating num)
{
    char text[40];
    snprintf(text, sizeof(text), "%.17g", num);
    oputz(&g->out, text);
    if (!strpbrk(text, ".eEni")) {
        oputz(&g->out, ".0");
    }
}


// The function of the run-time support for an arithmetic operator
static const char* arithmetic_function(expr_tag tag)
{
    switch (tag) {
        case e_mul: return "rt_mul";
        case e_div: return "rt_div";
        case e_add: return "rt_add";
        case e_sub: return "rt_sub";
        default:    return NULL;
    }
}


// Whether the arithmetic 'expr' needs no check: + - * whose result has
// bounds cannot overflow, as the analysis keeps them far from it, and / by
// a whole number that is never 0 cannot divide by zero, nor overflow, as the
// result is at most the dividend; nor / by a number that is never 0 when
// the result has bounds
static bool no_check(const ast_expr* expr)
{
    const ast_known_real* result = &expr->known.number.real;
    if (expr->tag == e_div) {
        const ast_expr* divisor = expr->arguments.items[1];
        const ast_known_int* whole = &divisor->known.number.int_val;
        const ast_known_real* real = &divisor->known.number.real;
        if (whole->good && (whole->min_value > 0 || whole->max_value < 0)) {
            return true;
        }
        // A divisor that is never 0 might still be small enough for an
        // overflow, but not if the result has bounds
        return real->good && (real->min_value > 0 || real->max_value < 0) && result->good;
    }
    return bounded(&expr->known.number.int_val) || result->good;
}


// The C operator of a comparison, NULL if it has none
static const char* binary_operator(expr_tag tag)
{
    switch (tag) {
        case e_eq:  return "==";
        case e_ne:  return "!=";
        case e_lt:  return "<";
        case e_le:  return "<=";
        case e_gt:  return ">";
        case e_ge:  return ">=";
        default:    return NULL;
    }
}


// Whether 'tag' compares, giving -1 for true and 0 for false
static bool is_comparison(expr_tag tag)
{
    return tag == e_eq || tag == e_ne || tag == e_lt || tag == e_le || tag == e_gt
           || tag == e_ge;
}


// The C function of a built-in function with one numeric argument, NULL if
// it has none. Those that may stop with an error also take the line
static const char* math_function(expr_tag tag)
{
    switch (tag) {
        case e_ABS: return "fabs";
        case e_ATN: return "atan";
        case e_COS: return "cos";
        case e_EXP: return "rt_exp";
        case e_INT: return "floor";
        case e_LOG: return "rt_log";
        case e_RND: return "rnd_basic";
        case e_SGN: return "rt_sgn";
        case e_SIN: return "sin";
        case e_SQR: return "rt_sqr";
        case e_TAN: return "tan";
        case e_PEEK: return "rt_peek";
        case e_USR: return "rt_usr";
        default:    return NULL;
    }
}


// Whether the function of 'tag' may stop with an error, and so takes the line
static bool takes_line(expr_tag tag)
{
    return tag == e_EXP || tag == e_LOG || tag == e_SQR || tag == e_PEEK || tag == e_USR;
}


// Whether 'expr' can only be -1 or 0: a comparison, or AND, OR or NOT of
// such. Then AND, OR and NOT work as in logic, and can be done as C does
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


// Whether 'x' and 'y' are the same expression of literals and variables,
// which then have the same value, as they have no effect
static bool same_expr(const ast_expr* x, const ast_expr* y)
{
    if (x->tag != y->tag || x->arguments.count != y->arguments.count) {
        return false;
    }
    if (x->tag == e_number && x->known.number.value != y->known.number.value) {
        return false;
    }
    if (x->tag == e_varref && x->analysis.symbol != y->analysis.symbol) {
        return false;
    }
    if (x->tag != e_number && x->tag != e_varref && x->tag != e_add && x->tag != e_sub
            && x->tag != e_mul && x->tag != e_div && x->tag != e_INT
            && x->tag != e_unary_minus && x->tag != e_unary_plus) {
        return false;
    }
    for (size_t i = 0; i < x->arguments.count; ++i) {
        if (!same_expr(x->arguments.items[i], y->arguments.items[i])) {
            return false;
        }
    }
    return true;
}


// Whether the comparison 'expr' is A/B=INT(A/B), either way round, of A and
// B in integers with B never 0, see int_quotient()
static bool divisibility(const ast_expr* expr)
{
    const ast_expr* x = expr->arguments.items[0];
    const ast_expr* y = expr->arguments.items[1];
    if (x->tag == e_INT) {
        const ast_expr* swap = x;
        x = y;
        y = swap;
    }
    return y->tag == e_INT && x->tag == e_div && int_quotient(x)
           && same_expr(x, y->arguments.items[0]);
}


// 'expr' as a condition in C, without -1 or 0: "a < b" for a comparison,
// '&', '|' and '!' for AND, OR and NOT of truths, and "x != 0" for anything
// else, as the condition of IF. Not "&&" and "||", as they would leave out
// the right side, which may have an effect, as RND does
static void put_condition(generator* g, const ast_expr* expr)
{
    if (is_comparison(expr->tag) && expr->arguments.items[0]->result == r_string) {
        // By code point, as the C64 compares PETSCII codes
        oputz(&g->out, "bstr_compare(");
        put_sexpr(g, expr->arguments.items[0]);
        oputz(&g->out, ", ");
        put_sexpr(g, expr->arguments.items[1]);
        oprint(&g->out, ") $Z 0", binary_operator(expr->tag));
    } else if ((expr->tag == e_eq || expr->tag == e_ne) && divisibility(expr)) {
        // A/B=INT(A/B): whether B goes up in A
        const ast_expr* q = expr->arguments.items[0]->tag == e_div
                            ? expr->arguments.items[0] : expr->arguments.items[1];
        oputz(&g->out, "(");
        put_int_expr(g, q->arguments.items[0]);
        oputz(&g->out, " % ");
        put_int_expr(g, q->arguments.items[1]);
        oprint(&g->out, ") $Z 0", expr->tag == e_eq ? "==" : "!=");
    } else if (is_comparison(expr->tag) && int_expr(expr->arguments.items[0])
               && int_expr(expr->arguments.items[1])) {
        put_int_expr(g, expr->arguments.items[0]);
        oprint(&g->out, " $Z ", binary_operator(expr->tag));
        put_int_expr(g, expr->arguments.items[1]);
    } else if (is_comparison(expr->tag)) {
        put_expr(g, expr->arguments.items[0]);
        oprint(&g->out, " $Z ", binary_operator(expr->tag));
        put_expr(g, expr->arguments.items[1]);
    } else if ((expr->tag == e_AND || expr->tag == e_OR) && is_truth(expr)) {
        // The casts tell clang that '&' and '|' are meant, so both sides
        // are computed, which matters when they call functions
        oputz(&g->out, "(int)(");
        put_condition(g, expr->arguments.items[0]);
        oprint(&g->out, ") $Z (int)(", expr->tag == e_AND ? "&" : "|");
        put_condition(g, expr->arguments.items[1]);
        oputc(&g->out, ')');
    } else if (expr->tag == e_NOT && is_truth(expr)) {
        oputz(&g->out, "!(");
        put_condition(g, expr->arguments.items[0]);
        oputc(&g->out, ')');
    } else if (int_expr(expr)) {
        put_int_expr(g, expr);
        oputz(&g->out, " != 0");
    } else {
        put_expr(g, expr);
        oputz(&g->out, " != 0");
    }
}


// A numeric expression, in parentheses unless it is a single value
static void put_expr(generator* g, const ast_expr* expr)
{
    if (expr->result != r_number) {
        unsupported_expr(g, expr);
    }
    if (expr == g->chained) {
        oputz(&g->out, "b_chain");
        return;
    }
    // A call computed first, see put_calls()
    for (size_t i = 0; i < g->call_count; ++i) {
        if (g->calls[i] == expr) {
            oprint(&g->out, "b_n$N", i + 1);
            return;
        }
    }
    if (expr->tag == e_INT && int_expr(expr)) {
        oputz(&g->out, "(floating)");
        put_int_expr(g, expr);
        return;
    }
    const char* function = math_function(expr->tag);
    if (expr->tag == e_USR) {
        g->open_used = true;    // the machine code may use the disks
    }
    switch (expr->tag) {
        case e_number:
            put_number(g, expr->known.number.value);
            break;
        case e_varref:
            put_variable(g, expr);
            break;
        case e_unary_plus:
            put_expr(g, expr->arguments.items[0]);
            break;
        case e_unary_minus:
            oputz(&g->out, "(-");
            put_expr(g, expr->arguments.items[0]);
            oputc(&g->out, ')');
            break;
        case e_power:
            oputz(&g->out, "rt_power(");
            put_expr(g, expr->arguments.items[0]);
            oputz(&g->out, ", ");
            put_expr(g, expr->arguments.items[1]);
            oprint(&g->out, ", $L)", expr->line->lineno);
            break;
        case e_mul:
        case e_div:
        case e_add:
        case e_sub:
            if (int_expr(expr)) {
                oputz(&g->out, "(floating)");
                put_int_expr(g, expr);
                break;
            }
            if (no_check(expr) || g->unchecked) {
                // It cannot overflow or divide by zero, as the analysis
                // found, or the chain it is in is checked at its end
                oputc(&g->out, '(');
                put_expr(g, expr->arguments.items[0]);
                oprint(&g->out, " $Z ", expr->tag == e_add ? "+" : expr->tag == e_sub ? "-"
                                        : expr->tag == e_mul ? "*" : "/");
                put_expr(g, expr->arguments.items[1]);
                oputc(&g->out, ')');
                break;
            }
            // Checked for overflow and division by zero
            oprint(&g->out, "$Z(", arithmetic_function(expr->tag));
            put_expr(g, expr->arguments.items[0]);
            oputz(&g->out, ", ");
            put_expr(g, expr->arguments.items[1]);
            oprint(&g->out, ", $L)", expr->line->lineno);
            break;
        case e_eq:
        case e_ne:
        case e_lt:
        case e_le:
        case e_gt:
        case e_ge:
            oputz(&g->out, "(");
            put_condition(g, expr);
            oputz(&g->out, " ? -1.0 : 0.0)");
            break;
        case e_AND:
        case e_OR:
            if (is_truth(expr)) {
                // In parentheses, as C compilers warn of '&' and '|' before '?'
                oputz(&g->out, "((");
                put_condition(g, expr);
                oputz(&g->out, ") ? -1.0 : 0.0)");
                break;
            }
            oprint(&g->out, "$Z(", expr->tag == e_AND ? "rt_and" : "rt_or");
            put_expr(g, expr->arguments.items[0]);
            oputz(&g->out, ", ");
            put_expr(g, expr->arguments.items[1]);
            oprint(&g->out, ", $L)", expr->line->lineno);
            break;
        case e_always_true:
            // '<=>' on the C64: true, but both sides are computed, as they
            // may have an effect, as RND does. A string has none, beyond
            // its temporary, which is computed anyway
            if (expr->arguments.items[0]->result == r_number) {
                oputz(&g->out, "((void)");
                put_expr(g, expr->arguments.items[0]);
                oputz(&g->out, ", (void)");
                put_expr(g, expr->arguments.items[1]);
                oputz(&g->out, ", -1.0)");
            } else {
                oputz(&g->out, "-1.0");
            }
            break;
        case e_TI:
            oputz(&g->out, "(floating)clock_jiffies()");
            break;
        case e_ST:
            oputz(&g->out, "rt_st()");
            break;
        case e_FN:
            oprint(&g->out, "b_fn$Z_$R(", g->sfx, expr->analysis.symbol->normalized->text);
            put_expr(g, expr->arguments.items[0]);
            oprint(&g->out, ", $L)", expr->line->lineno);
            break;
        case e_LEN:
            oputz(&g->out, "(floating)bstr_len(");
            put_sexpr(g, expr->arguments.items[0]);
            oputc(&g->out, ')');
            break;
        case e_ASC:
        case e_VAL:
            oprint(&g->out, "$Z(", expr->tag == e_ASC ? "rt_asc" : "rt_val");
            put_sexpr(g, expr->arguments.items[0]);
            oprint(&g->out, ", $L)", expr->line->lineno);
            break;
        case e_FRE:
        case e_POS:
            // The argument is of any type, and a string is not used; any
            // temporary it needs is computed and released, without effect
            oprint(&g->out, "$Z(", expr->tag == e_FRE ? "rt_fre" : "rt_pos");
            if (expr->arguments.items[0]->result == r_string) {
                oputz(&g->out, "0.0");
            } else {
                put_expr(g, expr->arguments.items[0]);
            }
            oputc(&g->out, ')');
            break;
        case e_NOT:
            if (is_truth(expr)) {
                oputz(&g->out, "(");
                put_condition(g, expr);
                oputz(&g->out, " ? -1.0 : 0.0)");
                break;
            }
            oputz(&g->out, "rt_not(");
            put_expr(g, expr->arguments.items[0]);
            oprint(&g->out, ", $L)", expr->line->lineno);
            break;
        default:
            if (!function) {
                unsupported_expr(g, expr);
            }
            oprint(&g->out, "$Z(", function);
            put_expr(g, expr->arguments.items[0]);
            if (takes_line(expr->tag)) {
                oprint(&g->out, ", $L", expr->line->lineno);
            }
            oputc(&g->out, ')');
            break;
    }
}


//=============================================================================
//  Statements
//=============================================================================

// Write a string as a C string literal. Only printable ASCII is written as
// it is, except '"', '\\' and '?' (as in trigraphs)
static void put_string_literal(generator* g, char_range str)
{
    oputc(&g->out, '"');
    for (size_t i = 0; i < str.len; ++i) {
        unsigned char ch = (unsigned char)str.str[i];
        if (ch == '"' || ch == '\\' || ch == '?') {
            oputc(&g->out, '\\');
            oputc(&g->out, (char)ch);
        } else if (ch >= 0x20u && ch < 0x7Fu) {
            oputc(&g->out, (char)ch);
        } else {
            char octal[8];
            snprintf(octal, sizeof(octal), "\\%03o", (unsigned)ch);
            oputz(&g->out, octal);
        }
    }
    oputc(&g->out, '"');
}


// The list of PRINT, PRINT# or CMD, from parameter 'first' of 'stmt', to
// rt_out. As on the C64, a new line ends it, unless its last item is ';',
// ',', TAB( or SPC(, or it has no items and 'empty' is false. Each item is a
// C statement of its own, with its own temporaries, so they are computed in
// order
static void put_print_list(generator* g, const ast_stmt* stmt, size_t first, bool empty)
{
    bool newline = empty;
    for (size_t i = first; i < stmt->param.count; ++i) {
        const ast_expr* item = stmt->param.items[i];
        newline = true;
        if (item->tag == e_semicolon) {
            newline = false;
        } else if (item->tag == e_comma) {
            newline = false;
            oputz(&g->out, "    print_comma(rt_out);\n");
        } else if (item->tag == e_TAB || item->tag == e_SPC) {
            newline = false;
            const ast_expr* arg = item->arguments.items[0];
            bool temps = open_temps(g, &arg, 1);
            oprint(&g->out, "$Z$Z(", g->ind, item->tag == e_TAB ? "rt_tab" : "rt_spc");
            put_expr(g, arg);
            oprint(&g->out, ", $L);\n", item->line->lineno);
            close_temps(g, temps);
        } else if (item->tag == e_string
                   && !memchr(literal_text(item->known.string.value).str, '\0',
                              literal_text(item->known.string.value).len)) {
            oputz(&g->out, "    oputz(rt_out, ");
            put_string_literal(g, literal_text(item->known.string.value));
            oputz(&g->out, ");\n");
        } else if (item->result == r_string) {
            bool temps = open_temps(g, &item, 1);
            oprint(&g->out, "$Zoputb(rt_out, ", g->ind);
            put_sexpr(g, item);
            oputz(&g->out, ");\n");
            close_temps(g, temps);
        } else if (item->result == r_number) {
            bool temps = open_temps(g, &item, 1);
            oprint(&g->out, "$Zprint_number(rt_out, ", g->ind);
            put_expr(g, item);
            oputz(&g->out, ");\n");
            close_temps(g, temps);
        } else {
            unsupported_expr(g, item);
        }
    }
    if (newline) {
        oputz(&g->out, "    print_newline(rt_out);\n");
    }
}


// PRINT, to the screen or the file of CMD
static void put_PRINT(generator* g, const ast_stmt* stmt)
{
    put_print_list(g, stmt, 0, true);
}


// A call of 'function' with the first 'count' parameters of 'stmt', numbers
// or borrowed strings, and the line
static void put_call(generator* g, const char* function, const ast_stmt* stmt, size_t count)
{
    const ast_expr* const* params = (const ast_expr* const*)stmt->param.items;
    bool temps = open_temps(g, params, count);
    oprint(&g->out, "$Z$Z(", g->ind, function);
    for (size_t i = 0; i < count; ++i) {
        if (params[i]->result == r_string) {
            put_sexpr(g, params[i]);
        } else {
            put_expr(g, params[i]);
        }
        oputz(&g->out, ", ");
    }
    oprint(&g->out, "$L);\n", stmt->line->lineno);
    close_temps(g, temps);
}


// WAIT address, mask, value to XOR; as on the C64, the value is 0 if left out
static void put_WAIT(generator* g, const ast_stmt* stmt)
{
    if (stmt->param.count == 3) {
        put_call(g, "rt_wait", stmt, 3);
        return;
    }
    const ast_expr* const* params = (const ast_expr* const*)stmt->param.items;
    bool temps = open_temps(g, params, 2);
    oprint(&g->out, "$Zrt_wait(", g->ind);
    put_expr(g, params[0]);
    oputz(&g->out, ", ");
    put_expr(g, params[1]);
    oprint(&g->out, ", 0.0, $L);\n", stmt->line->lineno);
    close_temps(g, temps);
}


// OPEN file, device, secondary address, name; as on the C64, the device is
// 1 (the tape) if left out, the secondary address 0 and the name ""
static void put_OPEN(generator* g, const ast_stmt* stmt)
{
    g->open_used = true;
    size_t count = stmt->param.count;
    const ast_expr* const* params = (const ast_expr* const*)stmt->param.items;
    bool temps = open_temps(g, params, count);
    oprint(&g->out, "$Zrt_open(", g->ind);
    put_expr(g, params[0]);
    oputz(&g->out, ", ");
    if (count > 1) {
        put_expr(g, params[1]);
    } else {
        oputz(&g->out, "1.0");
    }
    oputz(&g->out, ", ");
    if (count > 2) {
        put_expr(g, params[2]);
    } else {
        oputz(&g->out, "0.0");
    }
    oputz(&g->out, ", ");
    if (count > 3) {
        put_sexpr(g, params[3]);
    } else {
        oputz(&g->out, "NULL");
    }
    oprint(&g->out, ", $L);\n", stmt->line->lineno);
    close_temps(g, temps);
}


// LOAD in a program complex: the program it loads runs from its first line,
// as the function of the program returns its index to main(). The end of the
// program that follows in the code is not reached
static void put_load(generator* g, const ast_stmt* stmt)
{
    const codegen_options* complex = g->complex;
    for (size_t i = 0; complex && i < complex->load_count; ++i) {
        if (complex->loads[i] == stmt) {
            if (codegen_load_to_memory(stmt)) {
                g->open_used = true;
                const ast_expr* const* params = (const ast_expr* const*)stmt->param.items;
                bool temps = open_temps(g, params, 3);
                oprint(&g->out, "$Zrt_load_memory(", g->ind);
                put_sexpr(g, params[0]);
                oputz(&g->out, ", ");
                put_expr(g, params[1]);
                oputz(&g->out, ", ");
                put_expr(g, params[2]);
                oprint(&g->out, ", $L);\n", stmt->line->lineno);
                close_temps(g, temps);
            }
            oprint(&g->out, "    rt_load();\n    return $N;\n", complex->load_targets[i]);
            return;
        }
    }
    unsupported_stmt(g, stmt);
}


bool codegen_load_to_memory(const ast_stmt* stmt)
{
    if (stmt->tag != s_LOAD || stmt->param.count < 3) {
        return false;
    }
    const ast_known_number* sa = &stmt->param.items[2]->known.number;
    return !(sa->got_value && sa->value == 0);
}


// SAVE or VERIFY, as 'function', of name, device, secondary address, each
// of which may be left out: the name is "" then, which is an error, and the
// device 1, the tape, which means 8. The program is in b_program
static void put_program_stmt(generator* g, const ast_stmt* stmt, const char* function)
{
    g->open_used = true;
    g->list_used = true;
    g->save_used = true;
    size_t count = stmt->param.count;
    const ast_expr* const* params = (const ast_expr* const*)stmt->param.items;
    bool temps = open_temps(g, params, count);
    oprint(&g->out, "$Z$Z(&b_program$Z, ", g->ind, function, g->sfx);
    if (count > 0) {
        put_sexpr(g, params[0]);
    } else {
        oputz(&g->out, "NULL");
    }
    oputz(&g->out, ", ");
    if (count > 1) {
        put_expr(g, params[1]);
    } else {
        oputz(&g->out, "1.0");
    }
    oputz(&g->out, ", ");
    if (count > 2) {
        put_expr(g, params[2]);
    } else {
        oputz(&g->out, "0.0");
    }
    oprint(&g->out, ", $L);\n", stmt->line->lineno);
    close_temps(g, temps);
}


// PRINT# file, list: the list goes to the file, and after it PRINT writes
// to the screen again
static void put_PRINT_hash(generator* g, const ast_stmt* stmt)
{
    put_call(g, "rt_print_to", stmt, 1);
    put_print_list(g, stmt, 1, true);
    oprint(&g->out, "    rt_print_done($L);\n", stmt->line->lineno);
}


// CMD file, list: PRINT writes to the file from now on, the list first. CMD
// without a list writes nothing
static void put_CMD(generator* g, const ast_stmt* stmt)
{
    put_call(g, "rt_cmd", stmt, 1);
    put_print_list(g, stmt, 1, false);
}


// LIST, from the first line number of 'stmt' to the second. Without an end,
// the parser makes it the highest line number there can be, which is too
// large for a C constant without a suffix, so all the rest is NO_LINE_NUMBER
static void put_list(generator* g, const ast_stmt* stmt)
{
    line_number from = stmt->param.items[0]->src.lineno;
    line_number to = stmt->param.items[1]->src.lineno;
    g->list_used = true;
    oprint(&g->out, "    rt_list(b_listing$Z, $N, $L, ", g->sfx, g->prog->lines.count, from);
    if (to >= NO_LINE_NUMBER - 1) {
        oputz(&g->out, "NO_LINE_NUMBER);\n");
    } else {
        oprint(&g->out, "$L);\n", to);
    }
}


// The number in the dispatch of the block where 'edge' goes, the number of
// blocks for the end of the program if it has none
static size_t point_of(generator* g, const ast_edge* edge)
{
    if (edge->target) {
        return edge->target->index;
    }
    g->end_used = true;
    g->end_point = true;
    return g->cfg->count;
}


// LET 'target' = 'value'. As on the C64, an element of an array is found
// before the value is computed, so an error in its index comes first. A
// new string from the value is handed on to the variable as it is
// Whether the FOR 'stmt' adds in integers: its variable, limit and step are
// whole with bounds, as the analysis found. A limit of a fraction would be
// cut wrongly towards 0 as an integer
static bool whole_for(const ast_stmt* stmt)
{
    const ast_symbol* symbol = stmt->param.items[0]->analysis.symbol;
    return symbol && bounded(&symbol->known)
           && (symbol->type == v_float || symbol->type == v_integer)
           && bounded(&stmt->param.items[2]->known.number.int_val)
           && (stmt->param.count <= 3 || bounded(&stmt->param.items[3]->known.number.int_val));
}


// The FOR with a static frame that the NEXT 'stmt' always matches, for its
// variable 'i', or NULL if not so
static const ast_stmt* static_match(const ast_stmt* stmt, size_t i)
{
    const ast_matches* m = stmt->analysis.matches;
    if (!m || !m[i].known || m[i].count != 1 || m[i].may_fail
            || !m[i].stmts[0]->analysis.static_frame) {
        return NULL;
    }
    return m[i].stmts[0];
}


// The limit and step of each FOR with a static frame, which NEXT finds
// there instead of on the stack
static void put_frames(generator* g)
{
    bool any = false;
    for (size_t n = 0; n < g->cfg->count; ++n) {
        const ast_basic_block* block = g->cfg->blocks[n];
        const ast_stmt* last = block->stmts[block->count - 1];
        if (last->tag == s_FOR && last->analysis.static_frame) {
            oprint(&g->out, any ? "" : "\n");
            any = true;
            const char* type = whole_for(last) ? "integer" : "floating";
            oprint(&g->out, "static $Z b_limit$Z_$N;\nstatic $Z b_step$Z_$N;\n", type, g->sfx, n,
                   type, g->sfx, n);
        }
    }
}


static void put_var_name(generator* g, const ast_expr* expr);


// NEXT in 'line' of the FOR 'f', whose frame is static: the step is added
// as rt_next() does, and the loop goes on unless the variable has passed
// the limit in the direction of the step
static void put_static_next(generator* g, const ast_stmt* f, line_number line)
{
    const ast_expr* var = f->param.items[0];
    size_t n = f->analysis.block->index;
    const char* sfx = g->sfx;
    bool integer = var->src.varref.type == v_integer;
    bool whole = whole_for(f);
    oputz(&g->out, "    ");
    put_var_name(g, var);
    if (whole) {
        oprint(&g->out, " += b_step$Z_$N;\n", sfx, n);
    } else if (integer) {
        oputz(&g->out, " = rt_integer(rt_step((floating)");
        put_var_name(g, var);
        oprint(&g->out, ", b_step$Z_$N, $L), $L);\n", sfx, n, line, line);
    } else if (whole_var(var->analysis.symbol)) {
        // A whole number, as the analysis found
        oputz(&g->out, " = (integer)rt_step((floating)");
        put_var_name(g, var);
        oprint(&g->out, ", b_step$Z_$N, $L);\n", sfx, n, line);
    } else {
        oputz(&g->out, " = rt_step(");
        put_var_name(g, var);
        oprint(&g->out, ", b_step$Z_$N, $L);\n", sfx, n, line);
    }
    // The sign of the step, if the analysis knows it
    const ast_known_int* step = f->param.count > 3 ? &f->param.items[3]->known.number.int_val
                                                   : NULL;
    int sign = !step ? 1 : step->good && step->min_value > 0 ? 1
             : step->good && step->max_value < 0 ? -1 : 0;
    // A variable kept as a C integer is compared as a double, unless the
    // limit is an integer too
    bool cast = !whole && (integer || whole_var(var->analysis.symbol));
    oputz(&g->out, "    if (");
    if (sign != 0) {
        oputz(&g->out, cast ? "(floating)" : "");
        put_var_name(g, var);
        oprint(&g->out, " $Z b_limit$Z_$N", sign > 0 ? "<=" : ">=", sfx, n);
    } else {
        oputz(&g->out, "rt_goes_on(");
        oputz(&g->out, whole || cast ? "(floating)" : "");
        put_var_name(g, var);
        oprint(&g->out, ", b_limit$Z_$N, b_step$Z_$N)", sfx, n, sfx, n);
    }
    const ast_basic_block* loop = NULL;
    const ast_basic_block* block = f->analysis.block;
    for (size_t e = 0; e < block->edge_count; ++e) {
        if (block->edges[e].kind == edge_fall) {
            loop = block->edges[e].target;
        }
    }
    if (!loop) {
        panic("put_static_next(): a static FOR at the end of the program");
    }
    g->labelled[loop->index] = true;
    oprint(&g->out, ") goto b_B$N;\n", loop->index);
}


// 'expr', which the analysis found whole with bounds, as a C integer: in
// integers if it can be, else the double cast, which is exact
static void put_whole(generator* g, const ast_expr* expr)
{
    if (int_expr(expr)) {
        put_int_expr(g, expr);
    } else {
        oputz(&g->out, "(integer)");
        put_expr(g, expr);
    }
}


// Whether 'expr' uses the variable of 'symbol'
static bool uses_symbol(const ast_expr* expr, const ast_symbol* symbol)
{
    if (expr->tag == e_varref && expr->analysis.symbol == symbol) {
        return true;
    }
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        if (uses_symbol(expr->arguments.items[i], symbol)) {
            return true;
        }
    }
    return false;
}


// LET A$=A$+B$+..., where A$ is a string variable that the strings added do
// not use: they are appended to it, in place where it has room and no one
// else has it, which is how a string is usually built in a loop, and takes
// linear time instead of quadratic. Returns whether 'target' and 'value'
// are such
static bool put_append(generator* g, const ast_expr* target, const ast_expr* value)
{
    if (target->result != r_string || target->tag != e_varref || target->arguments.count > 0) {
        return false;
    }
    const ast_symbol* symbol = target->analysis.symbol;
    const ast_expr* added[16];
    size_t count = 0;
    const ast_expr* left = value;
    while (left->tag == e_concat && count < 16) {
        added[count++] = left->arguments.items[1];
        left = left->arguments.items[0];
    }
    if (count == 0 || left->tag != e_varref || left->arguments.count > 0
            || left->analysis.symbol != symbol) {
        return false;
    }
    for (size_t i = 0; i < count; ++i) {
        if (uses_symbol(added[i], symbol)) {
            return false;
        }
    }
    // In the order they are added: the last found is the first
    const ast_expr* in_order[16];
    for (size_t i = 0; i < count; ++i) {
        in_order[i] = added[count - 1 - i];
    }
    bool temps = open_temps(g, in_order, count);
    for (size_t i = 0; i < count; ++i) {
        oprint(&g->out, "$Zbstr_append(&", g->ind);
        put_sexpr(g, target);
        oputz(&g->out, ", ");
        put_sexpr(g, in_order[i]);
        oputz(&g->out, ");\n");
    }
    close_temps(g, temps);
    return true;
}


static void put_LET(generator* g, const ast_expr* target, const ast_expr* value);


// Whether 'expr' can neither stop the program nor have an effect: a number,
// a variable, an element that the analysis found within its array, with
// such indices, a C integer, or arithmetic of such without a check
static bool errorless(const ast_expr* expr)
{
    if (expr->result != r_number) {
        return false;
    }
    if (int_expr(expr)) {
        return true;
    }
    const ast_expr* const* arg = (const ast_expr* const*)expr->arguments.items;
    switch (expr->tag) {
        case e_number:
            return true;
        case e_varref:
            if (expr->arguments.count == 0) {
                return true;
            }
            if (!expr->analysis.in_bounds) {
                return false;
            }
            for (size_t i = 0; i < expr->arguments.count; ++i) {
                if (!errorless(arg[i])) {
                    return false;
                }
            }
            return true;
        case e_unary_plus:
        case e_unary_minus:
            return errorless(arg[0]);
        case e_add:
        case e_sub:
        case e_mul:
        case e_div:
            return no_check(expr) && errorless(arg[0]) && errorless(arg[1]);
        default:
            return false;
    }
}


// Whether 'expr' is a chain of + - * and minus, checked or not, of what is
// errorless(), and how many of its + - * need a check, in '*checks'. Without
// them, nothing in it can stop the program or have an effect, and as the
// program never has infinity or NaN, the result is infinite or NaN only if
// one of them overflowed
static bool is_chain(const ast_expr* expr, size_t* checks)
{
    if (errorless(expr)) {
        return true;
    }
    const ast_expr* const* arg = (const ast_expr* const*)expr->arguments.items;
    switch (expr->tag) {
        case e_unary_plus:
        case e_unary_minus:
            return is_chain(arg[0], checks);
        case e_add:
        case e_sub:
        case e_mul:
            *checks += no_check(expr) ? 0 : 1;
            return is_chain(arg[0], checks) && is_chain(arg[1], checks);
        default:
            return false;
    }
}


// LET of a number 'value' that is a chain of + - * with at least two
// checks, to 'target', a variable or an element that the analysis found
// within its array: computed without the checks, and then checked once,
// which is cheaper. If it overflowed, it is computed again with them, which
// stops the program with the error of the first overflow, as without the
// chain: the same operations in the same order, with nothing between them
// that could stop the program first or have an effect. Otherwise the result
// is the same to the last bit. Returns false for any other LET
static bool put_chain(generator* g, const ast_expr* target, const ast_expr* value)
{
    size_t checks = 0;
    if (value->result != r_number || !is_chain(value, &checks) || checks < 2
        || (target->arguments.count > 0 && !target->analysis.in_bounds)) {
        return false;
    }
    const char* ind = g->ind;
    oprint(&g->out, "$Z{\n$Z    floating b_chain = ", ind, ind);
    g->unchecked = true;
    put_expr(g, value);
    g->unchecked = false;
    oprint(&g->out, ";\n$Z    if (!isfinite(b_chain)) {\n$Z        b_chain = ", ind, ind);
    put_expr(g, value);
    oprint(&g->out, ";\n$Z    }\n", ind);
    g->ind = strcmp(ind, "    ") == 0 ? "        " : "            ";
    g->chained = value;
    put_LET(g, target, value);
    g->chained = NULL;
    g->ind = ind;
    oprint(&g->out, "$Z}\n", ind);
    return true;
}


static void put_LET(generator* g, const ast_expr* target, const ast_expr* value)
{
    if (put_append(g, target, value)) {
        return;
    }
    if (!g->chained && put_chain(g, target, value)) {
        return;
    }
    if (target->tag == e_TI_dollar) {
        bool temps = open_temps(g, &value, 1);
        oprint(&g->out, "$Zrt_set_clock(", g->ind);
        put_sexpr(g, value);
        oprint(&g->out, ", $L);\n", value->line->lineno);
        close_temps(g, temps);
        return;
    }
    bool string = target->result == r_string;
    varref_type type = target->src.varref.type;
    bool integer = type == v_integer || type == v_integer_array;
    bool block;
    if (target->arguments.count > 0) {
        block = true;
        oputz(&g->out, "    {\n");
        g->ind = "        ";
        for (size_t i = 0; i < target->arguments.count; ++i) {
            hoist(g, target->arguments.items[i]);
        }
        oprint(&g->out, "        $Z* b_element = ",
               string ? "bstring" : integer ? "integer" : "floating");
        put_array_call(g, target, string ? "rt_selem" : integer ? "rt_ielem" : "rt_elem");
        oputz(&g->out, ";\n");
        hoist(g, value);
        oputz(&g->out, string ? "        bstr_set(b_element, " : "        *b_element = ");
    } else {
        block = open_temps(g, &value, 1);
        oputz(&g->out, g->ind);
        if (string) {
            oputz(&g->out, "bstr_set(&");
            put_sexpr(g, target);
            oputz(&g->out, ", ");
        } else {
            put_var_name(g, target);
            oputz(&g->out, " = ");
        }
    }
    if (string && is_owned(value)) {
        compiler.codegen.taken = temp_of(value);
        put_sexpr(g, value);
        oputc(&g->out, ')');
    } else if (string) {
        oputz(&g->out, "bstr_retain(");
        put_sexpr(g, value);
        oputz(&g->out, "))");
    } else if (integer && int_expr(value)) {
        // Whole already, and within the bounds of an integer
        put_int_expr(g, value);
    } else if (integer) {
        // Rounded down, as on the C64, but to 64 bits
        oputz(&g->out, "rt_integer(");
        put_expr(g, value);
        oprint(&g->out, ", $L)", value->line->lineno);
    } else if (target->arguments.count == 0 && whole_var(target->analysis.symbol)) {
        // A whole number, as the analysis found, so the cast is exact
        if (int_expr(value)) {
            put_int_expr(g, value);
        } else {
            oputz(&g->out, "(integer)");
            put_expr(g, value);
        }
    } else {
        put_expr(g, value);
    }
    oputz(&g->out, ";\n");
    close_temps(g, block);
}


static size_t def_number(const ast_stmt* stmt);


// Store in 'target' the value of 'value', C code for a number or an owned
// string, as READ and INPUT do. An element of an array is found first, and
// 'value' is evaluated after that. TI$ sets the clock, as LET does
static void put_store(generator* g, const ast_expr* target, const char* value, line_number line)
{
    if (target->tag == e_TI_dollar) {
        oprint(&g->out, "$Z{\n$Z    bstring b_clock = $Z;\n", g->ind, g->ind, value);
        oprint(&g->out, "$Z    rt_set_clock(b_clock, $L);\n", g->ind, line);
        oprint(&g->out, "$Z    bstr_release(b_clock);\n$Z}\n", g->ind, g->ind);
        return;
    }
    varref_type type = target->src.varref.type;
    bool string = target->result == r_string;
    bool integer = type == v_integer || type == v_integer_array;
    bool block = target->arguments.count > 0;
    const char* ind = g->ind;
    if (block) {
        oprint(&g->out, "$Z{\n", ind);
        g->ind = strcmp(ind, "    ") == 0 ? "        " : "            ";
        for (size_t i = 0; i < target->arguments.count; ++i) {
            hoist(g, target->arguments.items[i]);
        }
        oprint(&g->out, "$Z$Z* b_element = ", g->ind,
               string ? "bstring" : integer ? "integer" : "floating");
        put_array_call(g, target, string ? "rt_selem" : integer ? "rt_ielem" : "rt_elem");
        oputz(&g->out, ";\n");
        oprint(&g->out, string ? "$Zbstr_set(b_element, " : "$Z*b_element = ", g->ind);
    } else {
        oputz(&g->out, g->ind);
        if (string) {
            oputz(&g->out, "bstr_set(&");
            put_sexpr(g, target);
            oputz(&g->out, ", ");
        } else {
            put_var_name(g, target);
            oputz(&g->out, " = ");
        }
    }
    if (integer) {
        oprint(&g->out, "rt_integer($Z, $L);\n", value, line);
    } else if (!block && whole_var(target->analysis.symbol)) {
        oprint(&g->out, "(integer)$Z;\n", value);
    } else {
        oprint(&g->out, "$Z$Z;\n", value, string ? ")" : "");
    }
    if (block) {
        release_temps(g);
        oprint(&g->out, "$Z}\n", ind);
        g->ind = ind;
    }
}


// READ into 'target' in 'line'. As for LET, an element of an array is found
// before the item is read
// PERF: where the analysis can follow the order of READ and RESTORE, it
//       knows which item each READ takes, so the checks for the end of the
//       DATA and for a number could be left out, and a number taken as a
//       constant
static void put_READ(generator* g, const ast_expr* target, line_number line)
{
    char value[64];
    snprintf(value, sizeof(value), "%s(%llu)",
             target->result == r_string ? "rt_read_string" : "rt_read_number",
             (unsigned long long)line);
    put_store(g, target, value, line);
}


// INPUT in 'line': a loop with rt_input() as its condition, which goes
// round again only when a field cannot be read (REDO FROM START). Each
// value is read before an element of an array is found for it, so leaving
// the loop never leaves temporaries behind
static void put_INPUT(generator* g, const ast_stmt* stmt)
{
    line_number line = stmt->line->lineno;
    size_t first = 0;
    bool number = false;
    bool string = false;
    for (size_t i = 0; i < stmt->param.count; ++i) {
        const ast_expr* param = stmt->param.items[i];
        if (param->tag == e_string) {
            first = i + 1;
        } else if (param->result == r_string) {
            string = true;
        } else {
            number = true;
        }
    }
    oputz(&g->out, "    while (rt_input(");
    if (first > 0) {
        put_string_literal(g, literal_text(stmt->param.items[0]->known.string.value));
    } else {
        oputz(&g->out, "NULL");
    }
    oputz(&g->out, ")) {\n");
    if (number) {
        oputz(&g->out, "        floating b_n;\n");
    }
    if (string) {
        oputz(&g->out, "        bstring b_s;\n");
    }
    g->ind = "        ";
    for (size_t i = first; i < stmt->param.count; ++i) {
        const ast_expr* target = stmt->param.items[i];
        bool is_string = target->result == r_string;
        if (is_string) {
            oputz(&g->out, "        if (!rt_input_string(&b_s)) {\n");
        } else {
            oprint(&g->out, "        if (!rt_input_number(&b_n, $L)) {\n", line);
        }
        oputz(&g->out, "            continue;\n        }\n");
        put_store(g, target, is_string ? "b_s" : "b_n", line);
    }
    g->ind = "    ";
    oputz(&g->out, "        rt_input_end();\n    }\n");
}


// INPUT# and GET#: 'begin' checks the file, then each variable gets what
// the function 'number' or 'string' gives, called with the line, or for
// 'string' without it if 'string_line' is false
static void put_file_read(generator* g, const ast_stmt* stmt, const char* begin,
                          const char* number, const char* string, bool string_line)
{
    line_number line = stmt->line->lineno;
    put_call(g, begin, stmt, 1);
    for (size_t i = 1; i < stmt->param.count; ++i) {
        const ast_expr* target = stmt->param.items[i];
        char value[64];
        if (target->result == r_string && !string_line) {
            snprintf(value, sizeof(value), "%s()", string);
        } else if (target->result == r_string) {
            snprintf(value, sizeof(value), "%s(%llu)", string, (unsigned long long)line);
        } else {
            snprintf(value, sizeof(value), "%s(%llu)", number, (unsigned long long)line);
        }
        put_store(g, target, value, line);
    }
}


// Whether the DEF FN 'stmt' may give another value each time, as it calls RND
typedef struct {
    generator*          g;
    const ast_symbol*   fn;
    int                 depth;
    bool                found;
} impure_search;


static bool is_impure(generator* g, const ast_expr* expr, int depth);


static void find_impure_def(void* user, ast_stmt* stmt)
{
    impure_search* search = (impure_search*)user;
    if (stmt->tag == s_DEF && stmt->param.items[0]->analysis.symbol == search->fn
            && is_impure(search->g, stmt->param.items[1], search->depth + 1)) {
        search->found = true;
    }
}


// Whether 'expr' calls RND or USR, directly or in the body of a DEF FN it
// calls
static bool is_impure(generator* g, const ast_expr* expr, int depth)
{
    if (depth > 8) {
        return true;    // FN in FN without end: to be sure
    }
    if (expr->tag == e_RND || expr->tag == e_USR) {
        return true;
    }
    if (expr->tag == e_FN) {
        impure_search search = { g, expr->analysis.symbol, depth, false };
        ast_visit_stmts((ast_prog*)g->prog, find_impure_def, &search);
        if (search.found) {
            return true;
        }
    }
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        if (is_impure(g, expr->arguments.items[i], depth)) {
            return true;
        }
    }
    return false;
}


// Whether 'expr' is itself a call that may give another value each time:
// RND, USR, or FN of a body that calls them
static bool is_impure_call(generator* g, const ast_expr* expr)
{
    if (expr->tag == e_RND || expr->tag == e_USR) {
        return true;
    }
    if (expr->tag != e_FN) {
        return false;
    }
    impure_search search = { g, expr->analysis.symbol, 0, false };
    ast_visit_stmts((ast_prog*)g->prog, find_impure_def, &search);
    return search.found;
}


// The number of such calls in 'expr'
static size_t count_calls(generator* g, const ast_expr* expr)
{
    size_t count = is_impure_call(g, expr) ? 1 : 0;
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        count += count_calls(g, expr->arguments.items[i]);
    }
    return count;
}


// Compute the calls in 'expr' into b_n1 on, the parts of each first, in the
// order in which BASIC computes them
static void compute_calls(generator* g, const ast_expr* expr)
{
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        compute_calls(g, expr->arguments.items[i]);
    }
    if (is_impure_call(g, expr) && g->call_count < MAX_CALLS) {
        oprint(&g->out, "        floating b_n$N = ", g->call_count + 1);
        put_expr(g, expr);
        oputz(&g->out, ";\n");
        g->calls[g->call_count++] = expr;
    }
}


// A statement with more than one call of RND, or of FN that calls RND,
// computes them first, in the order of BASIC, from left to right, the
// parts of an expression before it: C computes the operands of an operator
// and the arguments of a function in any order, and so would take the
// numbers of RND in another order. Opens a block and returns whether it did,
// for close_calls()
static bool put_calls(generator* g, const ast_stmt* stmt)
{
    if (stmt->tag == s_DEF) {
        return false;   // Its body is computed where FN is
    }
    size_t count = 0;
    for (size_t i = 0; i < stmt->param.count; ++i) {
        if (stmt->param.items[i]) {
            count += count_calls(g, stmt->param.items[i]);
        }
    }
    if (count < 2) {
        return false;
    }
    oputz(&g->out, "    {\n");
    for (size_t i = 0; i < stmt->param.count; ++i) {
        if (stmt->param.items[i]) {
            compute_calls(g, stmt->param.items[i]);
        }
    }
    return true;
}


static void close_calls(generator* g, bool opened)
{
    if (opened) {
        oputz(&g->out, "    }\n");
        g->call_count = 0;
    }
}


// A statement other than the last of its block, or the part of the last that
// is done before the jump
static void put_stmt(generator* g, const ast_stmt* stmt, const ast_basic_block* block)
{
    switch (stmt->tag) {
        case s_nop:
        case s_DATA:
            break;
        case s_READ:
            for (size_t i = 0; i < stmt->param.count; ++i) {
                put_READ(g, stmt->param.items[i], stmt->line->lineno);
            }
            break;
        case s_INPUT:
            put_INPUT(g, stmt);
            break;
        case s_OPEN:
            put_OPEN(g, stmt);
            break;
        case s_CLOSE:
            put_call(g, "rt_close", stmt, 1);
            break;
        case s_POKE:
            put_call(g, "rt_poke", stmt, 2);
            break;
        case s_WAIT:
            put_WAIT(g, stmt);
            break;
        case s_SYS:
            g->end_used = true;
            g->open_used = true;    // the machine code may use the disks
            oprint(&g->out, "$Zif (!rt_sys(", g->ind);
            put_expr(g, stmt->param.items[0]);
            oprint(&g->out, ", $L)) goto b_end;\n", stmt->line->lineno);
            break;
        case s_LOAD:
            put_load(g, stmt);
            break;
        case s_SAVE:
            put_program_stmt(g, stmt, "rt_save");
            break;
        case s_VERIFY:
            put_program_stmt(g, stmt, "rt_verify");
            break;
        case s_SYSTEM:
            put_call(g, "rt_system", stmt, 1);
            break;
        case s_PRINT_hash:
            put_PRINT_hash(g, stmt);
            break;
        case s_CMD:
            put_CMD(g, stmt);
            break;
        case s_INPUT_hash:
            put_file_read(g, stmt, "rt_input_file", "rt_input_file_number",
                          "rt_input_file_string", true);
            break;
        case s_GET_hash:
            put_file_read(g, stmt, "rt_get_file", "rt_get_file_number", "rt_get_file_string",
                          false);
            break;
        case s_GET:
            for (size_t i = 0; i < stmt->param.count; ++i) {
                const ast_expr* target = stmt->param.items[i];
                char value[64];
                if (target->result == r_string) {
                    snprintf(value, sizeof(value), "rt_get_string()");
                } else {
                    snprintf(value, sizeof(value), "rt_get_number(%llu)",
                             (unsigned long long)stmt->line->lineno);
                }
                put_store(g, target, value, stmt->line->lineno);
            }
            break;
        case s_RESTORE:
            oputz(&g->out, "    rt_restore();\n");
            break;
        case s_LET:
            put_LET(g, stmt->param.items[0], stmt->param.items[1]);
            break;
        case s_DIM:
            // A simple variable in DIM only makes it exist, as it does
            for (size_t i = 0; i < stmt->param.count; ++i) {
                const ast_expr* array = stmt->param.items[i];
                if (array->arguments.count == 0) {
                    continue;
                }
                bool temps = open_temps(g, (const ast_expr* const*)array->arguments.items,
                                        array->arguments.count);
                oputz(&g->out, g->ind);
                put_array_call(g, array, "rt_dim");
                oputz(&g->out, ";\n");
                close_temps(g, temps);
            }
            break;
        case s_PRINT:
            put_PRINT(g, stmt);
            break;
        case s_FOR: {
            // As on the C64, the variable first, then TO and STEP, which
            // may use it. Their temporaries are in the block of the limit
            const ast_expr* start = stmt->param.items[1];
            bool integer = stmt->param.items[0]->src.varref.type == v_integer;
            // A variable stored as a C integer gets a whole start. A
            // variable that the analysis found whole with bounds, with a
            // limit and step that are, adds in integers: rt_for_whole(). A
            // limit of a fraction would be cut wrongly towards 0
            const ast_symbol* symbol = stmt->param.items[0]->analysis.symbol;
            bool stored = integer || whole_var(symbol);
            bool whole = whole_for(stmt);
            bool temps = open_temps(g, &start, 1);
            oputz(&g->out, g->ind);
            put_var_name(g, stmt->param.items[0]);
            if (stored && (whole || whole_var(symbol) || int_expr(start))) {
                oputz(&g->out, " = ");
                put_whole(g, start);
            } else {
                oputz(&g->out, integer ? " = rt_integer(" : " = ");
                put_expr(g, start);
                if (integer) {
                    oprint(&g->out, ", $L)", stmt->line->lineno);
                }
            }
            oputz(&g->out, ";\n");
            close_temps(g, temps);
            oputz(&g->out, "    {\n");
            g->ind = "        ";
            hoist(g, stmt->param.items[2]);
            if (stmt->param.count > 3) {
                hoist(g, stmt->param.items[3]);
            }
            if (whole) {
                // The analysis found the limit and step whole with bounds
                oputz(&g->out, "        integer b_limit = ");
                put_whole(g, stmt->param.items[2]);
                oputz(&g->out, ";\n        integer b_step = ");
                if (stmt->param.count > 3) {
                    put_whole(g, stmt->param.items[3]);
                } else {
                    oputz(&g->out, "1");
                }
            } else {
                oputz(&g->out, "        floating b_limit = ");
                put_expr(g, stmt->param.items[2]);
                oputz(&g->out, ";\n        floating b_step = ");
                if (stmt->param.count > 3) {
                    put_expr(g, stmt->param.items[3]);
                } else {
                    oputz(&g->out, "1.0");
                }
            }
            oputz(&g->out, ";\n");
            release_temps(g);
            if (stmt->analysis.static_frame) {
                // Not on the stack: NEXT knows where they are
                size_t n = stmt->analysis.block->index;
                oprint(&g->out, "        b_limit$Z_$N = b_limit;\n        b_step$Z_$N = b_step;\n"
                       "    }\n", g->sfx, n, g->sfx, n);
                g->ind = "    ";
                break;
            }
            oputz(&g->out, whole ? "        rt_for_whole(&" : stored ? "        rt_for_int(&"
                                                                     : "        rt_for(&");
            put_var_name(g, stmt->param.items[0]);
            oprint(&g->out, ", b_limit, b_step, $N, $L);\n    }\n", point_of(g, &block->edges[0]),
                   stmt->line->lineno);
            g->ind = "    ";
            break;
        }
        case s_NEXT:
            // For each variable, or the FOR on top: a FOR whose frame is
            // static is known, so the loop goes on without the stack
            for (size_t i = 0; i < (stmt->param.count > 0 ? stmt->param.count : 1); ++i) {
                const ast_stmt* f = static_match(stmt, i);
                if (f) {
                    put_static_next(g, f, stmt->line->lineno);
                    continue;
                }
                g->dispatch = true;
                if (stmt->param.count == 0) {
                    oprint(&g->out, "    b_point = rt_next(NULL, $L);\n"
                           "    if (b_point >= 0) goto b_dispatch;\n", stmt->line->lineno);
                } else {
                    oputz(&g->out, "    b_point = rt_next(&");
                    put_var_name(g, stmt->param.items[i]);
                    oprint(&g->out, ", $L);\n    if (b_point >= 0) goto b_dispatch;\n",
                           stmt->line->lineno);
                }
            }
            break;
        case s_GOSUB:
            // A static frame is not kept: its RETURN knows where to go
            if (!stmt->analysis.static_frame) {
                oprint(&g->out, "    rt_gosub($N, $L);\n", point_of(g, &block->edges[1]),
                       stmt->line->lineno);
            }
            break;
        case s_RETURN: {
            // To after the only GOSUB it can go back to, if there is one
            const ast_matches* m = stmt->analysis.matches;
            if (m && m->known && m->count == 1 && !m->may_fail) {
                // After the GOSUB, or the end of the program if it is last
                const ast_basic_block* gosub = m->stmts[0]->analysis.block;
                const ast_basic_block* after = NULL;
                for (size_t e = 0; e < gosub->edge_count; ++e) {
                    if (gosub->edges[e].kind == edge_resume) {
                        after = gosub->edges[e].target;
                    }
                }
                if (m->stmts[0]->analysis.static_frame) {
                    oputz(&g->out, "    ");
                } else {
                    oprint(&g->out, "    (void)rt_return($L);\n    ", stmt->line->lineno);
                }
                if (after) {
                    g->labelled[after->index] = true;
                    oprint(&g->out, "goto b_B$N;\n", after->index);
                } else {
                    g->end_used = true;
                    oputz(&g->out, "goto b_end;\n");
                }
                break;
            }
            g->dispatch = true;
            oprint(&g->out, "    b_point = rt_return($L);\n    goto b_dispatch;\n",
                   stmt->line->lineno);
            break;
        }
        case s_STOP:
            oprint(&g->out, "    rt_stop($L);\n", stmt->line->lineno);
            break;
        case s_DEF:
            // From now on, FN calls the function of this DEF
            oprint(&g->out, "    b_fd_$R = $N;\n",
                   stmt->param.items[0]->analysis.symbol->normalized->text,
                   def_number(stmt));
            break;
        case s_CLR:
        case s_RUN:
            // RUN is CLR and a jump to its line, or to the beginning
            g->clr_used = true;
            put_clr_call(g);
            break;
        case s_LIST:
            // The end of the program follows
            g->list_used = true;
            put_list(g, stmt);
            break;
        case s_IF:
        case s_GOTO:
        case s_ON_GOTO:
        case s_ON_GOSUB:
        case s_END:
        case s_NEW:
            // NEW in a program ends it, as END does: what it clears is never
            // used again
            break;
        case s_CONT:
            // The jump back to CONT itself follows
            oputz(&g->out, "    rt_cont();\n");
            break;
        default:
            unsupported_stmt(g, stmt);
    }
}


// Whether 'edge' from 'block' goes on to the next block, which comes right
// after it
static bool goes_on(const ast_basic_block* block, const ast_edge* edge)
{
    return edge->target && edge->target->index == block->index + 1;
}


// A jump along 'edge' from 'block', or nothing if it goes on to the next
// block, which comes right after it
static void put_jump(generator* g, const ast_basic_block* block, const ast_edge* edge,
                     const ast_stmt* last)
{
    if (edge->kind == edge_error) {
        const ast_expr* bad = NULL;
        for (size_t i = 0; i < last->param.count; ++i) {
            const ast_expr* param = last->param.items[i];
            if (param->tag == e_lineno && !param->analysis.target) {
                bad = param;
                break;
            }
        }
        if (!bad) {
            unsupported_stmt(g, last);
        }
        begin_error(g, last->line, bad->source_pos);
        msg_print("Line $L does not exist", bad->src.lineno);
        end_error();
    }
    if (!edge->target) {
        g->end_used = true;
        oputz(&g->out, "goto b_end;\n");
    } else if (goes_on(block, edge)) {
        oputz(&g->out, "// on to the next block\n");
    } else {
        g->labelled[edge->target->index] = true;
        oprint(&g->out, "goto b_B$N;\n", edge->target->index);
    }
}


// The condition of IF: b_true if it was computed into it
static void put_if_condition(generator* g, const ast_expr* cond, bool in_truth)
{
    if (in_truth) {
        oputz(&g->out, "b_true");
    } else {
        put_condition(g, cond);
    }
}


// IF at the end of 'block': its condition and the jumps to the body and to
// the next line, without a jump where it goes on to the next block
static void put_if(generator* g, const ast_basic_block* block, const ast_stmt* stmt)
{
    const ast_edge* if_true = &block->edges[0];
    const ast_edge* if_false = &block->edges[1];
    const ast_expr* cond = stmt->param.items[0];
    // With temporaries, the condition is computed into b_true, and they
    // are released before the jump
    bool temps = open_temps(g, &cond, 1);
    if (temps) {
        g->truth_used = true;
        oprint(&g->out, "$Zb_true = ", g->ind);
        put_condition(g, cond);
        oputz(&g->out, ";\n");
        close_temps(g, true);
    }
    oputz(&g->out, "    if (");
    if (!goes_on(block, if_true)) {
        put_if_condition(g, cond, temps);
        oputz(&g->out, ") ");
        put_jump(g, block, if_true, stmt);
        oputz(&g->out, "    ");
        put_jump(g, block, if_false, stmt);
    } else if (!goes_on(block, if_false)) {
        oputz(&g->out, "!(");
        put_if_condition(g, cond, temps);
        oputz(&g->out, ")) ");
        put_jump(g, block, if_false, stmt);
    } else {
        put_if_condition(g, cond, temps);
        oputz(&g->out, ") {}\n");
    }
}


// ON ... GOTO or ON ... GOSUB at the end of 'block': a switch on the number,
// with a case for each line number, and then the jump on after ON. Its edges
// are one for each line number, in order, and then the one on after it. A
// case always jumps, even to the next block, as it would otherwise go on to
// the next case
static void put_on(generator* g, const ast_basic_block* block, const ast_stmt* stmt)
{
    size_t targets = stmt->param.count - 1;
    const ast_edge* after = &block->edges[targets];
    bool gosub = stmt->tag == s_ON_GOSUB;
    const ast_expr* number = stmt->param.items[0];
    // With temporaries, the number is computed into b_value, and they are
    // released before the jump
    bool temps = open_temps(g, &number, 1);
    if (temps) {
        g->value_used = true;
        oprint(&g->out, "$Zb_value = ", g->ind);
        put_expr(g, number);
        oputz(&g->out, ";\n");
        close_temps(g, true);
    }
    oputz(&g->out, "    switch (rt_on(");
    if (temps) {
        oputz(&g->out, "b_value");
    } else {
        put_expr(g, number);
    }
    oprint(&g->out, ", $L)) {\n", stmt->line->lineno);
    for (size_t i = 0; i < targets; ++i) {
        const ast_edge* edge = &block->edges[i];
        oprint(&g->out, "        case $N: ", i + 1);
        if (gosub && edge->kind != edge_error) {
            oprint(&g->out, "rt_gosub($N, $L); ", point_of(g, after), stmt->line->lineno);
        }
        if (edge->kind == edge_error || !edge->target) {
            put_jump(g, block, edge, stmt);
        } else {
            g->labelled[edge->target->index] = true;
            oprint(&g->out, "goto b_B$N;\n", edge->target->index);
        }
    }
    oputz(&g->out, "    }\n    ");
    put_jump(g, block, after, stmt);
}


// The jumps at the end of 'block'
static void put_jumps(generator* g, const ast_basic_block* block)
{
    const ast_stmt* last = block->stmts[block->count - 1];
    if (last->tag == s_IF) {
        put_if(g, block, last);
        return;
    }
    if (last->tag == s_ON_GOTO || last->tag == s_ON_GOSUB) {
        put_on(g, block, last);
        return;
    }
    for (size_t e = 0; e < block->edge_count; ++e) {
        const ast_edge* edge = &block->edges[e];
        switch (edge->kind) {
            case edge_loop:
            case edge_return:
            case edge_call:
                break;
            case edge_fall:
            case edge_goto:
            case edge_run:
            case edge_cont:
            case edge_done:
            case edge_error:
                oputz(&g->out, "    ");
                put_jump(g, block, edge, last);
                break;
            case edge_exit:
                // GOSUB last in the program still jumps to the subroutine,
                // which returns to the end
                oputz(&g->out, "    ");
                if (last->tag == s_GOSUB && block->edges[0].kind == edge_call) {
                    put_jump(g, block, &block->edges[0], last);
                } else {
                    put_jump(g, block, edge, last);
                }
                break;
            case edge_resume:
                // After the call: GOSUB jumps to the subroutine
                oputz(&g->out, "    ");
                put_jump(g, block, &block->edges[0], last);
                break;
            default:
                unsupported_stmt(g, last);
        }
    }
}


// Write the comment with the source of 'line'. A '\\' or '/' at the end would
// join the next line to it, through a backslash or the trigraph "??/"
static void put_line_comment(generator* g, const ast_line* line)
{
    oprint(&g->out, "    // $Z", line->source);
    size_t len = strlen(line->source);
    if (len > 0 && (line->source[len - 1] == '\\' || line->source[len - 1] == '/')) {
        oputc(&g->out, '.');
    }
    oputc(&g->out, '\n');
}


// The code of 'block', without its label. Where a line of the program begins,
// a line with LINE_MARK and the line in the text of the program comes first,
// which generate_c() takes out again, and turns into #line where it should
static void put_block(generator* g, const ast_basic_block* block)
{
    const ast_line* line = NULL;
    for (size_t k = 0; k < block->count; ++k) {
        const ast_stmt* stmt = block->stmts[k];
        if (stmt->line != line) {
            line = stmt->line;
            if (line->text_line > 0) {
                oprint(&g->out, "$C$N\n", LINE_MARK, line->text_line);
            }
            put_line_comment(g, line);
        }
        // The last statement may have a part in put_jumps()
        bool calls = put_calls(g, stmt);
        put_stmt(g, stmt, block);
        if (k + 1 < block->count) {
            close_calls(g, calls);
        } else {
            put_jumps(g, block);
            close_calls(g, calls);
        }
    }
}


//=============================================================================
//  Functions of DEF FN
//=============================================================================

// Each DEF FN in the text is a C function, b_fn_NAME_N for the N:th DEF of
// NAME. Running a DEF sets b_fd_NAME to its N, and FN calls b_fn_NAME(),
// which calls the function of the DEF run last, or stops if none has been;
// CLR sets b_fd_NAME back to 0, as the C64 forgets its functions. As on the
// C64, the parameter is the variable of that name: it is set for the call
// and put back after it


// Add 'stmt' to the DEF FN statements; 'user' is unused
static void collect_def(void* user, ast_stmt* stmt)
{
    unused(user);
    if (stmt->tag == s_DEF) {
        if (compiler.codegen.def_count == compiler.codegen.def_cap) {
            compiler.codegen.def_cap = compiler.codegen.def_cap == 0 ? 16
                                     : compiler.codegen.def_cap * 2;
            compiler.codegen.defs = (const ast_stmt**)xrealloc(
                (void*)compiler.codegen.defs,
                alloc_mul(compiler.codegen.def_cap, sizeof(const ast_stmt*)));
        }
        compiler.codegen.defs[compiler.codegen.def_count++] = stmt;
    }
}


// The symbol of the function that the DEF FN 'stmt' defines
static const ast_symbol* def_symbol(const ast_stmt* stmt)
{
    return stmt->param.items[0]->analysis.symbol;
}


// The number of the DEF FN 'stmt' among those of its function, from 1
static size_t def_number(const ast_stmt* stmt)
{
    size_t number = 0;
    for (size_t i = 0; i < compiler.codegen.def_count; ++i) {
        const ast_stmt* def = compiler.codegen.defs[i];
        number += def_symbol(def) == def_symbol(stmt);
        if (def == stmt) {
            return number;
        }
    }
    panic("def_number(): a DEF FN that was not collected");
    return 0;
}


// The C function of the DEF FN 'stmt'
static void put_def_function(generator* g, const ast_stmt* stmt)
{
    const ast_expr* fn = stmt->param.items[0];
    const ast_expr* parameter = fn->arguments.items[0];
    const ast_expr* body = stmt->param.items[1];
    oprint(&g->out, "\n\nstatic floating b_fn$Z_$R_$N(floating b_arg)\n{\n", g->sfx,
           def_symbol(stmt)->normalized->text, def_number(stmt));
    put_line_comment(g, stmt->line);
    // The parameter may be an integer, if every argument is a whole number
    bool whole = whole_var(parameter->analysis.symbol);
    oprint(&g->out, "    $Z b_saved = ", whole ? "integer" : "floating");
    put_var_name(g, parameter);
    oputz(&g->out, ";\n    floating b_result;\n    ");
    put_var_name(g, parameter);
    oputz(&g->out, whole ? " = (integer)b_arg;\n" : " = b_arg;\n");
    // More than one call of RND in the body are computed first, in order
    bool calls = count_calls(g, body) > 1;
    if (calls) {
        oputz(&g->out, "    {\n");
        compute_calls(g, body);
    }
    bool temps = open_temps(g, &body, 1);
    oprint(&g->out, "$Zb_result = ", g->ind);
    put_expr(g, body);
    oputz(&g->out, ";\n");
    close_temps(g, temps);
    close_calls(g, calls);
    oputz(&g->out, "    ");
    put_var_name(g, parameter);
    oputz(&g->out, " = b_saved;\n    return b_result;\n}\n");
}


// The functions of DEF FN, and for each name the function FN calls
static void put_functions(generator* g)
{
    for (const ast_symbol* symbol = g->prog->analysis.symbols.first; symbol;
         symbol = symbol->next) {
        if (symbol->type == v_FN) {
            oprint(&g->out, "static floating b_fn$Z_$R(floating b_arg, line_number b_line);\n",
                   g->sfx, symbol->normalized->text);
        }
    }
    for (size_t i = 0; i < compiler.codegen.def_count; ++i) {
        put_def_function(g, compiler.codegen.defs[i]);
    }
    for (const ast_symbol* symbol = g->prog->analysis.symbols.first; symbol;
         symbol = symbol->next) {
        if (symbol->type != v_FN) {
            continue;
        }
        const char* name = symbol->normalized->text.str;
        oprint(&g->out, "\n\nstatic floating b_fn$Z_$Z(floating b_arg, line_number b_line)\n"
               "{\n    switch (b_fd_$Z) {\n", g->sfx, name, name);
        size_t number = 0;
        for (size_t i = 0; i < compiler.codegen.def_count; ++i) {
            if (def_symbol(compiler.codegen.defs[i]) == symbol) {
                ++number;
                oprint(&g->out, "        case $N: return b_fn$Z_$Z_$N(b_arg);\n", number,
                       g->sfx, name, number);
            }
        }
        // Never returns, but NORETURN is empty in C99
        oprint(&g->out, "    }\n$Z    rt_undefined_fn(\"$R\", b_line);\n    return 0.0;\n}\n",
               number == 0 ? "    (void)b_arg;\n" : "",
               symbol->first_use->src.varref.used_name->text);
    }
}


//=============================================================================
//  Program
//=============================================================================

// Set '*(bool*)user' if the variable of 'expr' is that of the symbol in
// the second element
static void find_use(void* user, ast_expr* expr)
{
    const void** find = (const void**)user;
    if (expr->tag == e_varref && expr->analysis.symbol == find[1]) {
        *(bool*)find[0] = true;
    }
}


// Whether the number variable of 'symbol' is a local variable of main(),
// not a static one: one program alone, not a complex, where nothing but
// main() uses it. A function of DEF FN may use any variable, and b_args()
// sets that of the number of arguments; CLR sets them in main() itself.
// PERF: a variable that is local, and whose address is not taken, cannot be
// changed by a store through a pointer, such as into an element of an
// array of the same C type, so the C compiler may keep it in a register;
// clang reloads a static one after every such store
static bool is_local(const generator* g, const ast_symbol* symbol)
{
    if (!g->locals || (symbol->type != v_float && symbol->type != v_integer)
            || symbol == g->arg_count) {
        return false;
    }
    bool used = false;
    const void* find[2] = { &used, symbol };
    for (size_t i = 0; i < compiler.codegen.def_count && !used; ++i) {
        const ast_stmt* def = compiler.codegen.defs[i];
        ast_visit_expr(def->param.items[0], find_use, NULL, (void*)find);
        ast_visit_expr(def->param.items[1], find_use, NULL, (void*)find);
    }
    return !used;
}


// The declaration of the variable of 'symbol'
static void put_variable_decl(generator* g, const ast_symbol* symbol)
{
    {
        const ast_expr* use = symbol->first_use;
        const char* name = symbol->normalized->text.str;
        if (symbol->type == v_float_array || symbol->type == v_integer_array
            || symbol->type == v_string_array) {
            // The name for messages as the program wrote it, with '$' or '%'
            bool strings = symbol->type == v_string_array;
            bool integers = symbol->type == v_integer_array;
            oprint(&g->out, "static rt_array $Z$Z = { \"",
                   strings ? "b_as_" : integers ? "b_ai_" : "b_a_", name);
            char_range used = use->src.varref.used_name->text;
            oputr(&g->out, used);
            oprint(&g->out, "$Z\", $N, $Z, NULL, 0, NULL };\n",
                   strings ? "$" : integers ? "%" : "", symbol->dimensions,
                   strings ? "rt_strings" : integers ? "rt_integers" : "rt_floats");
            return;
        }
        if (symbol->type == v_string) {
            oprint(&g->out, "static bstring b_s_$Z;\n", name);
            return;
        }
        if (symbol->type == v_integer) {
            oprint(&g->out, "static integer b_i_$Z;\n", name);
            return;
        }
        if (symbol->type == v_FN) {
            // Which DEF FN of it was run last, 0 if none
            oprint(&g->out, "static int b_fd_$Z;\n", name);
            return;
        }
        // A whole number with bounds, as the analysis found, is an integer
        oprint(&g->out, "static $Z b_f_$R;\n", whole_var(symbol) ? "integer" : "floating",
               symbol->normalized->text);
    }
}


// The static variables, all but those local to main()
static void put_variables(generator* g)
{
    for (const ast_symbol* symbol = g->prog->analysis.symbols.first; symbol;
         symbol = symbol->next) {
        if (!is_local(g, symbol)) {
            put_variable_decl(g, symbol);
        }
    }
}


// The variables local to main(), at its beginning, 0 as the static ones
// are. A variable may be set and never read, which C compilers warn of
static void put_local_variables(generator* g)
{
    for (const ast_symbol* symbol = g->prog->analysis.symbols.first; symbol;
         symbol = symbol->next) {
        if (!is_local(g, symbol)) {
            continue;
        }
        const char* name = symbol->normalized->text.str;
        const char* prefix = symbol->type == v_integer ? "b_i_" : "b_f_";
        bool whole = symbol->type == v_integer || whole_var(symbol);
        oprint(&g->out, "    $Z $Z$Z = $Z; (void)$Z$Z;\n", whole ? "integer" : "floating",
               prefix, name, whole ? "0" : "0.0", prefix, name);
    }
}


static void put_clr_variable(generator* g, const ast_symbol* symbol);


// CLR or RUN in main(): b_clr() and the variables local to main()
static void put_clr_call(generator* g)
{
    oputz(&g->out, "    b_clr();\n");
    for (const ast_symbol* symbol = g->prog->analysis.symbols.first; symbol;
         symbol = symbol->next) {
        if (is_local(g, symbol)) {
            put_clr_variable(g, symbol);
        }
    }
}


// The symbol of the variable 'name' of 'type' in the program, NULL if it is
// not used
static const ast_symbol* find_symbol(const generator* g, const char* name, varref_type type)
{
    ast_varref ref;
    ref.used_name = ustr_get_z(name);
    ref.normalized = normalize(ref.used_name);
    ref.type = type;
    ref.key = ast_varref_key(&ref);
    return (const ast_symbol*)symtab_find(&g->prog->analysis.symbols.table, ref.key);
}


// The variables of --args 'name' that the program uses: NAME% and NAME$().
// The array is set up by --args, so it cannot be in DIM, and has one index.
// With --args given, that is an error; by default, the program keeps its
// own NAME$() and NAME%, with a warning, and gets no arguments
static void find_args(generator* g, const char* name, bool given)
{
    g->arg_count = name ? find_symbol(g, name, v_integer) : NULL;
    g->arg_strings = name ? find_symbol(g, name, v_string_array) : NULL;
    const ast_symbol* array = g->arg_strings;
    const ast_line* line = NULL;
    size_t pos = 0;
    char_range used = range_z("");
    size_t indices = 0;
    if (array && array->dim) {
        line = array->dim->line;
        pos = array->dim->source_pos;
        used = array->dim->src.varref.used_name->text;
    } else if (array && array->dimensions != 1) {
        line = array->first_use->line;
        pos = array->first_use->source_pos;
        used = array->first_use->src.varref.used_name->text;
        indices = array->dimensions;
    }
    if (!line) {
        return;
    }
    if (given) {
        begin_error(g, line, pos);
        if (indices) {
            msg_print("$R$$() gets the arguments of the program by --args, so it has 1 index, "
                      "not $N", used, indices);
        } else {
            msg_print("$R$$() gets the arguments of the program by --args, so it cannot be in "
                      "DIM", used);
        }
        end_error();
    }
    location loc = { ast_prog_file(g->prog), line->lineno };
    msg_begin(msg_class_warning, &loc);
    msg_prog_line(line->source, pos);
    if (indices) {
        msg_print("$R$$() has $N indices", used, indices);
    } else {
        msg_print("$R$$() is in DIM", used);
    }
    msg_print(", so it is the program's own, and the arguments of the program are not "
              "given to it; --args=NAME gives them other names, and --no-args none");
    msg_report();
    g->arg_count = NULL;
    g->arg_strings = NULL;
}


// The function that gives the variables of --args the arguments, at the
// start and after CLR, or nothing if the program does not use them
static void put_args(generator* g)
{
    if (!g->arg_count && !g->arg_strings) {
        return;
    }
    oputz(&g->out, "\n\nstatic void b_args(void)\n{\n");
    if (g->arg_count) {
        oprint(&g->out, "    b_i_$R = rt_arg_count();\n", g->arg_count->normalized->text);
    }
    if (g->arg_strings) {
        oprint(&g->out, "    rt_args(&b_as_$R);\n", g->arg_strings->normalized->text);
    }
    oputz(&g->out, "}\n");
}


// What CLR does to the variable of 'symbol'
static void put_clr_variable(generator* g, const ast_symbol* symbol)
{
    const char* name = symbol->normalized->text.str;
    switch (symbol->type) {
        case v_float_array:  oprint(&g->out, "    rt_clr_array(&b_a_$Z);\n", name); break;
        case v_integer_array:oprint(&g->out, "    rt_clr_array(&b_ai_$Z);\n", name); break;
        case v_integer:      oprint(&g->out, "    b_i_$Z = 0;\n", name); break;
        case v_string_array: oprint(&g->out, "    rt_clr_array(&b_as_$Z);\n", name); break;
        case v_string:       oprint(&g->out, "    bstr_set(&b_s_$Z, NULL);\n", name); break;
        case v_FN:           oprint(&g->out, "    b_fd_$Z = 0;\n", name); break;
        default:             oprint(&g->out, "    b_f_$Z = 0.0;\n", name); break;
    }
}


static void put_clr_end(generator* g);


// The function of CLR, also called by RUN: all variables are 0 again, and
// the run-time state is cleared; the variables of --args get the arguments
// again
static void put_clr(generator* g)
{
    oputz(&g->out, "\n\nstatic void b_clr(void)\n{\n");
    for (const ast_symbol* symbol = g->prog->analysis.symbols.first; symbol;
         symbol = symbol->next) {
        if (!is_local(g, symbol)) {
            put_clr_variable(g, symbol);
        }
    }
    put_clr_end(g);
}


// The end of b_clr(): the run-time state, and the arguments again
static void put_clr_end(generator* g)
{
    oputz(&g->out, "    rt_clr();\n");
    if (g->arg_count || g->arg_strings) {
        oputz(&g->out, "    b_args();\n");
    }
    oputz(&g->out, "}\n");
}


// The string literals of the program, as constants: their declarations, or
// with 'init' the code that makes them, run once at the start
static void put_constants(generator* g, bool init)
{
    for (size_t i = 0; i < compiler.codegen.constant_count; ++i) {
        if (!init) {
            oprint(&g->out, "static bstring b_c$Z_$N;\n", g->sfx, i + 1);
            continue;
        }
        char_range text = literal_text(compiler.codegen.constants[i]->known.string.value);
        oprint(&g->out, "    b_c$Z_$N = bstr_constant(range_n(", g->sfx, i + 1);
        put_string_literal(g, text);
        oprint(&g->out, ", $N));\n", text.len);
    }
}


// The items of DATA, as a table for READ, or nothing if there are none
static void put_data(generator* g)
{
    const ast_data_ref_array* data = &g->prog->analysis.data;
    if (data->count == 0) {
        return;
    }
    oprint(&g->out, "\n\nstatic const rt_data_item b_data$Z[] = {\n", g->sfx);
    for (size_t i = 0; i < data->count; ++i) {
        const ast_data_item* item = data->items[i].item;
        char_range text = literal_text(item->text);
        oputz(&g->out, "    { ");
        put_string_literal(g, text);
        oprint(&g->out, ", $N, $Z, ", text.len, item->is_number ? "true" : "false");
        put_number(g, item->is_number ? item->number.value : 0);
        oprint(&g->out, ", $L },\n", data->items[i].line->lineno);
    }
    oputz(&g->out, "};\n");
}


static void put_bytes(generator* g, const char* array, const unsigned char* data, size_t size);


// The ROMs of --roms, as arrays, if 'options' has them
static void put_roms_data(generator* g, const codegen_options* options)
{
    if (options && options->roms[0]) {
        oputz(&g->out, "\n// The ROMs of --roms\n");
        put_bytes(g, "b_rom_basic", options->roms[0], 8192);
        put_bytes(g, "b_rom_kernal", options->roms[1], 8192);
        put_bytes(g, "b_rom_chargen", options->roms[2], 4096);
    }
}


// The ROMs of --roms into the memory, after rt_init()
static void put_roms_call(generator* g, const codegen_options* options)
{
    if (options && options->roms[0]) {
        oputz(&g->out, "    rt_roms(b_rom_basic, b_rom_kernal, b_rom_chargen);\n");
    }
}


// The disks, devices 8 to 15, as 'disks' says, or device 8 as the working
// directory if it is NULL or has none. An embedded disk has its files from
// put_embedded()
static void put_disks(generator* g, const disk_option* disks)
{
    bool any = false;
    for (size_t i = 0; disks && i < 8; ++i) {
        const disk_option* disk = &disks[i];
        if (!disk->path) {
            continue;
        }
        any = true;
        if (disk->image && disk->embed) {
            oprint(&g->out, "    rt_disk_image($N, &b_disk$N", i + 8, i + 8);
        } else if (disk->image) {
            oprint(&g->out, "    rt_disk_d64($N, ", i + 8);
            put_string_literal(g, range_z(disk->path));
        } else if (disk->embed) {
            char* name = dir_disk_name_of(disk->path);
            oprint(&g->out, "    rt_disk_embedded($N, ", i + 8);
            put_string_literal(g, range_z(name));
            xfree(name);
            if (g->embedded[i] > 0) {
                oprint(&g->out, ", b_disk$N, $N", i + 8, g->embedded[i]);
            } else {
                oputz(&g->out, ", NULL, 0");
            }
        } else {
            oprint(&g->out, "    rt_disk($N, ", i + 8);
            put_string_literal(g, range_z(disk->path));
        }
        oputz(&g->out, disk->read_only ? ", true);\n" : ", false);\n");
    }
    if (!any) {
        oputz(&g->out, "    rt_disk(8, \".\", false);\n");
    }
}


// The names of the files of an embedded disk, being collected
typedef struct {
    char**  names;
    size_t  count;
    size_t  cap;
} embedded_names;


static void add_embedded_name(void* user, const char* name, uint64_t size)
{
    (void)size;
    embedded_names* list = (embedded_names*)user;
    if (list->count == list->cap) {
        list->cap = list->cap < 16 ? 16 : list->cap * 2;
        list->names = (char**)xrealloc(list->names, alloc_mul(list->cap, sizeof(char*)));
    }
    size_t len = strlen(name);
    char* copy = (char*)xmalloc(len + 1);
    memcpy(copy, name, len + 1);
    list->names[list->count++] = copy;
}


// Order of two names for qsort()
static int compare_names(const void* a, const void* b)
{
    return strcmp(*(char* const*)a, *(char* const*)b);
}


// The 'size' bytes at 'data' as a C array named 'array'
static void put_bytes(generator* g, const char* array, const unsigned char* data, size_t size)
{
    oprint(&g->out, "static const unsigned char $Z[] = {", array);
    for (size_t i = 0; i < size; ++i) {
        if (i % 24 == 0) {
            oputz(&g->out, "\n    ");
        }
        digit_buffer digits;
        oputz(&g->out, uint_to_dec(&digits, data[i]));
        oputc(&g->out, ',');
    }
    oputz(&g->out, "\n};\n");
}


// The bytes of the file 'name' of the directory 'dir', as a C array named
// 'array', or nothing if it is empty; gives its size
static size_t put_embedded_file(generator* g, const char* dir, const char* name, const char* array)
{
    size_t dir_len = strlen(dir);
    size_t name_len = strlen(name);
    char* path = (char*)xmalloc(dir_len + 1 + name_len + 1);
    memcpy(path, dir, dir_len);
    path[dir_len] = '/';
    memcpy(path + dir_len + 1, name, name_len + 1);
    FILE* fp = fopen(path, "rb");
    if (!fp) {
        msg_error("--disk: the file $Z cannot be read to embed it", path);
    }
    size_t size = 0;
    size_t cap = 0;
    unsigned char* data = NULL;
    int ch;
    while ((ch = fgetc(fp)) != EOF) {
        if (size == cap) {
            cap = cap < 4096 ? 4096 : alloc_mul(cap, 2);
            data = (unsigned char*)xrealloc(data, cap);
        }
        data[size++] = (unsigned char)ch;
    }
    bool failed = ferror(fp) != 0;
    fclose(fp);
    if (failed) {
        msg_error("--disk: the file $Z cannot be read to embed it", path);
    }
    if (size > 0) {
        put_bytes(g, array, data, size);
    }
    xfree(data);
    xfree(path);
    return size;
}


const char* codegen_read_image(const char* path, drive_image* image)
{
    static char problem[512];
    FILE* fp = fopen(path, "rb");
    if (!fp) {
        snprintf(problem, sizeof(problem), "the image %s cannot be read", path);
        return problem;
    }
    size_t cap = 200000;
    unsigned char* bytes = (unsigned char*)xmalloc(cap);
    size_t size = fread(bytes, 1, cap, fp);
    bool failed = ferror(fp) != 0;
    fclose(fp);
    if (failed) {
        xfree(bytes);
        snprintf(problem, sizeof(problem), "the image %s cannot be read", path);
        return problem;
    }
    const char* why;
    bool read = d64_read(bytes, size, image, &why);
    xfree(bytes);
    if (!read) {
        snprintf(problem, sizeof(problem), "%s is not a .d64 image that can be read: %s",
                 path, why);
        return problem;
    }
    return NULL;
}


// The embedded image of the disk of device 'device', 'path', as C arrays:
// b_diskD_N with the bytes of each file, b_diskD_files with the files in the
// order of its directory, and b_diskD, the drive_image
static void put_embedded_image(generator* g, size_t device, const char* path)
{
    drive_image image;
    const char* problem = codegen_read_image(path, &image);
    if (problem) {
        msg_error("--disk: $Z", problem);
    }
    oprint(&g->out, "\n\n// The image of the disk of device $N, $Z\n\n", device, path);
    for (size_t k = 0; k < image.count; ++k) {
        if (image.files[k].size > 0) {
            char array[48];
            snprintf(array, sizeof(array), "b_disk%u_%u", (unsigned)device, (unsigned)(k + 1));
            put_bytes(g, array, image.files[k].data, image.files[k].size);
        }
    }
    if (image.count > 0) {
        oprint(&g->out, "\nstatic const drive_image_file b_disk$N_files[] = {\n", device);
        for (size_t k = 0; k < image.count; ++k) {
            const drive_image_file* file = &image.files[k];
            oputz(&g->out, "    { ");
            put_string_literal(g, range_z(file->name));
            if (file->type) {
                oprint(&g->out, ", '$C', ", file->type);
            } else {
                oputz(&g->out, ", 0, ");
            }
            oprint(&g->out, "$Z, $Z, $N, ", file->locked ? "true" : "false",
                   file->closed ? "true" : "false", (size_t)file->blocks);
            if (file->size > 0) {
                oprint(&g->out, "b_disk$N_$N, $N },\n", device, k + 1, file->size);
            } else {
                oputz(&g->out, "NULL, 0 },\n");
            }
        }
        oputz(&g->out, "};\n");
    }
    oprint(&g->out, "\nstatic const drive_image b_disk$N = { ", device);
    put_string_literal(g, range_z(image.name));
    oputz(&g->out, ", ");
    put_string_literal(g, range_z(image.id));
    oprint(&g->out, ", $N, ", (size_t)image.free);
    if (image.count > 0) {
        oprint(&g->out, "b_disk$N_files, $N };\n", device, image.count);
    } else {
        oputz(&g->out, "NULL, 0 };\n");
    }
    d64_image_free(&image);
}


// The files of the embedded disks of 'disks', as C arrays: for an image, as
// put_embedded_image() writes them; for a directory, for device D, b_diskD_N
// with the bytes of each file and b_diskD with the files, sorted by name.
// Their number is in g->embedded
static void put_embedded(generator* g, const disk_option* disks)
{
    for (size_t i = 0; disks && i < 8; ++i) {
        g->embedded[i] = 0;
        const disk_option* disk = &disks[i];
        if (!disk->path || !disk->embed) {
            continue;
        }
        if (disk->image) {
            put_embedded_image(g, i + 8, disk->path);
            continue;
        }
        embedded_names list = { NULL, 0, 0 };
        if (!dir_embedded_files(disk->path, add_embedded_name, &list)) {
            msg_error("--disk: the directory $Z cannot be read to embed it", disk->path);
        }
        if (list.count > 1) {
            qsort(list.names, list.count, sizeof(char*), compare_names);
        }
        if (list.count == 0) {
            continue;
        }
        oprint(&g->out, "\n\n// The files of the disk of device $N, $Z\n\n", i + 8, disk->path);
        size_t* sizes = (size_t*)xmalloc(alloc_mul(list.count, sizeof(size_t)));
        for (size_t k = 0; k < list.count; ++k) {
            char array[48];
            snprintf(array, sizeof(array), "b_disk%u_%u", (unsigned)(i + 8), (unsigned)(k + 1));
            sizes[k] = put_embedded_file(g, disk->path, list.names[k], array);
        }
        oprint(&g->out, "\nstatic const drive_static_file b_disk$N[] = {\n", i + 8);
        for (size_t k = 0; k < list.count; ++k) {
            oputz(&g->out, "    { ");
            put_string_literal(g, range_z(list.names[k]));
            if (sizes[k] > 0) {
                oprint(&g->out, ", b_disk$N_$N, $N },\n", i + 8, k + 1, sizes[k]);
            } else {
                oputz(&g->out, ", NULL, 0 },\n");
            }
            xfree(list.names[k]);
        }
        oputz(&g->out, "};\n");
        xfree(sizes);
        xfree(list.names);
        g->embedded[i] = list.count;
    }
}


// The lines of the program as LIST shows them, or nothing if there is no LIST
static void put_listing(generator* g)
{
    if (!g->list_used) {
        return;
    }
    const ast_line_array* lines = &g->prog->lines;
    oprint(&g->out, "\n\nstatic const rt_listed b_listing$Z[] = {\n", g->sfx);
    for (size_t i = 0; i < lines->count; ++i) {
        const ast_line* line = lines->items[i];
        const char* text = line->listing ? line->listing : line->source;
        oprint(&g->out, "    { $L, ", line->lineno);
        put_string_literal(g, range_z(text));
        oputz(&g->out, " },\n");
    }
    oputz(&g->out, "};\n");
}


// The program for SAVE and VERIFY: b_listing, and as the C64 saves it, if
// every character is in PETSCII, or nothing if they are not used
static void put_program(generator* g)
{
    if (!g->save_used) {
        return;
    }
    const ast_line_array* lines = &g->prog->lines;
    petscii_line* crunch = xmalloc_array(petscii_line, lines->count + 1);
    for (size_t i = 0; i < lines->count; ++i) {
        const ast_line* line = lines->items[i];
        crunch[i].number = (size_t)line->lineno;
        crunch[i].text = line->listing ? line->listing : line->source;
    }
    char_buffer prg;
    cbuf_init(&prg, 0);
    size_t bad = 0;
    bool ok = petscii_crunch(&prg, crunch, lines->count, &bad);
    xfree(crunch);
    oprint(&g->out, "\n\nstatic const rt_program b_program$Z = { b_listing$Z, $N, ", g->sfx,
           g->sfx, lines->count);
    if (ok) {
        put_string_literal(g, cbuf_getr(&prg));
        oprint(&g->out, ", $N, 0 };\n", cbuf_len(&prg));
    } else {
        oprint(&g->out, "NULL, 0, $N };\n", bad);
    }
    cbuf_free(&prg);
}


// The number of the line that is being written to 'out', which began with
// line 'first_line' at 'begin'
static size_t line_now(const char_buffer* out, size_t begin, size_t first_line)
{
    char_range text = cbuf_getr(out);
    size_t line = first_line;
    for (size_t i = begin; i < text.len; ++i) {
        line += text.str[i] == '\n';
    }
    return line;
}


// #line for the line after it, as the place in the C file where it is
static void put_c_line(generator* g, const char_buffer* out, size_t begin,
                       const codegen_options* options)
{
    oprint(&g->out, "#line $N ", line_now(out, begin, options->first_line) + 1);
    put_string_literal(g, range_z(options->c_file));
    oputc(&g->out, '\n');
}


// Copy the code of the blocks in 'body' to 'g', taking out the marks of lines
// of the program and, with options->bas_file, putting #line before every line
// of code there. Returns whether any #line was written
static bool put_body(generator* g, char_range body, const codegen_options* options)
{
    bool marked = false;
    size_t line = 0;
    const char* end = body.str + body.len;
    for (const char* begin = body.str; begin < end;) {
        const char* eol = begin;
        while (eol < end && *eol != '\n') {
            ++eol;
        }
        char_range text = range_n(begin, (size_t)(eol - begin));
        begin = eol < end ? eol + 1 : eol;
        if (text.len > 0 && text.str[0] == LINE_MARK) {
            uint64_t number = 0;
            dec_to_uint64(&number, range_n(text.str + 1, text.len - 1));
            line = (size_t)number;
            continue;
        }
        bool comment = text.len >= 6 && text.str[4] == '/' && text.str[5] == '/';
        bool code = text.len > 4 && text.str[0] == ' ' && !comment;
        if (code && options && options->bas_file && line > 0) {
            oprint(&g->out, "#line $N ", line);
            put_string_literal(g, range_z(options->bas_file));
            oputc(&g->out, '\n');
            marked = true;
        }
        oputr(&g->out, text);
        oputc(&g->out, '\n');
    }
    return marked;
}


// Set up 'g' for 'prog', which is program 'sfx' of the complex of
// 'complex', or "" and NULL if alone
static void begin_generator(generator* g, const ast_prog* prog, const char* sfx,
                            const codegen_options* complex)
{
    g->prog = prog;
    g->cfg = &prog->analysis.cfg;
    if (compiler.codegen.cap < g->cfg->count) {
        xfree(compiler.codegen.labelled);
        compiler.codegen.cap = g->cfg->count;
        compiler.codegen.labelled = xmalloc_array(bool, g->cfg->count);
    }
    g->labelled = compiler.codegen.labelled;
    for (size_t n = 0; n < g->cfg->count; ++n) {
        g->labelled[n] = false;
    }
    g->end_used = false;
    g->unchecked = false;
    g->chained = NULL;
    g->locals = false;
    g->dispatch = false;
    g->end_point = false;
    g->clr_used = false;
    g->list_used = false;
    g->open_used = false;
    g->save_used = false;
    g->truth_used = false;
    g->value_used = false;
    g->call_count = 0;
    g->arg_count = NULL;
    g->arg_strings = NULL;
    g->ind = "    ";
    g->sfx = sfx;
    g->complex = complex;
    compiler.codegen.temp_count = 0;
    compiler.codegen.taken = 0;
    compiler.codegen.constant_count = 0;
}


// The first pass over the program of 'g', after its variables: the functions
// of DEF FN into compiler.codegen.functions, and the blocks to
// compiler.codegen.body, which finds the errors, the constants and which
// labels are used
static void first_pass(generator* g)
{
    compiler.codegen.def_count = 0;
    ast_visit_stmts(g->prog, collect_def, NULL);
    cbuf_clear(&compiler.codegen.functions);
    cbuf_ostream(&g->out, &compiler.codegen.functions);
    put_functions(g);
    cbuf_ostream(&g->out, &compiler.codegen.body);
    for (size_t n = 0; n < g->cfg->count; ++n) {
        put_block(g, g->cfg->blocks[n]);
        oputc(&g->out, '\n');
    }
}


// The second pass over the program of 'g', after first_pass(): the blocks,
// now with the labels that are used, to 'out', where the C program began at
// 'begin', and the dispatch
static void second_pass(generator* g, char_buffer* out, size_t begin,
                        const codegen_options* options)
{
    // The blocks again, now with the labels that are used
    // PERF: generating twice is simple, but could be avoided by writing the
    //       labels in a pass over the edges first
    char_buffer* body = &compiler.codegen.body;
    bool c_lines = options && options->c_file;
    // The dispatch jumps to every place where NEXT and RETURN go on
    for (size_t n = 0; g->dispatch && n < g->cfg->count; ++n) {
        if (g->cfg->blocks[n]->return_point_of) {
            g->labelled[n] = true;
        }
    }
    cbuf_clear(body);
    cbuf_ostream(&g->out, body);
    for (size_t n = 0; n < g->cfg->count; ++n) {
        const ast_basic_block* block = g->cfg->blocks[n];
        if (g->labelled[n]) {
            oprint(&g->out, "b_B$N:\n", n);
        }
        put_block(g, block);
        oputc(&g->out, '\n');
    }
    cbuf_ostream(&g->out, out);
    if (put_body(g, cbuf_getr(body), options) && c_lines) {
        put_c_line(g, out, begin, options);
    }

    if (g->dispatch) {
        oputz(&g->out, "b_dispatch:\n    switch (b_point) {\n");
        for (size_t n = 0; n < g->cfg->count; ++n) {
            if (g->cfg->blocks[n]->return_point_of) {
                oprint(&g->out, "        case $N: goto b_B$N;\n", n, n);
            }
        }
        if (g->end_point) {
            oprint(&g->out, "        case $N: goto b_end;\n", g->cfg->count);
        }
        oputz(&g->out, "    }\n    rt_error(NO_LINE_NUMBER, \"Bad point in the dispatch\");\n\n");
    }
}


static void generate_complex(char_buffer* out, const codegen_options* options);


// Write the C code of 'prog'
// PERF: the whole program is one main(), with a label for every block and
//       a dispatch. C compilers can take far more than linear time to
//       optimize a very large function with many gotos, so a BASIC program
//       of some thousand lines may take long to compile, and be optimized
//       less. The plan is to move chunks of blocks out into functions of
//       their own; measure with a large program first
void generate_c(char_buffer* out, const ast_prog* prog, const codegen_options* options)
{
    char_buffer* body = &compiler.codegen.body;
    cbuf_clear(body);
    size_t begin = cbuf_len(out);
    bool c_lines = options && options->c_file;

    if (options && options->progs) {
        generate_complex(out, options);
        return;
    }

    generator g;
    begin_generator(&g, prog, "", NULL);

    // The variables and blocks first, as they find the errors, and the blocks
    // decide which labels are used. Nothing goes to 'out' before that
    cbuf_ostream(&g.out, body);
    find_args(&g, options ? options->args : NULL, options && options->args_given);
    put_variables(&g);
    first_pass(&g);
    g.locals = true;

    cbuf_ostream(&g.out, out);
    oputz(&g.out, "\n\n");
    if (c_lines) {
        put_c_line(&g, out, begin, options);
    }
    oprint(&g.out, "// The program $Z\n\n", ast_prog_file(prog));
    put_variables(&g);
    put_constants(&g, false);
    put_frames(&g);
    put_data(&g);
    put_listing(&g);
    put_program(&g);
    oputr(&g.out, cbuf_getr(&compiler.codegen.functions));
    put_args(&g);
    if (g.clr_used) {
        put_clr(&g);
    }
    if (g.open_used) {
        put_embedded(&g, options ? options->disks : NULL);
    }
    put_roms_data(&g, options);
    oputz(&g.out, "\n\nint main(int argc, char* argv[])\n{\n");
    put_local_variables(&g);
    if (g.dispatch) {
        oputz(&g.out, "    int b_point;\n");
    }
    if (g.truth_used) {
        oputz(&g.out, "    int b_true;\n");
    }
    if (g.value_used) {
        oputz(&g.out, "    floating b_value;\n");
    }
    oputz(&g.out, "    rt_init(argc, argv);\n");
    put_roms_call(&g, options);
    if (options && options->debug) {
        oputz(&g.out, "    rt_debug();\n");
    }
    if (g.open_used) {
        put_disks(&g, options ? options->disks : NULL);
    }
    if (prog->analysis.data.count > 0) {
        oprint(&g.out, "    rt_data(b_data, $N);\n", prog->analysis.data.count);
    }
    put_constants(&g, true);
    if (g.arg_count || g.arg_strings) {
        oputz(&g.out, "    b_args();\n");
    }
    oputc(&g.out, '\n');

    second_pass(&g, out, begin, options);
    if (g.end_used) {
        oputz(&g.out, "b_end:\n");
    }
    oputz(&g.out, "    return rt_end();\n}\n");
}


//=============================================================================
//  Program complex
//=============================================================================

// The symbol of the variable of 'symbol', of program 'k' of the complex of
// 'options', in one of the programs before it, where it is declared, with
// its index in 'index'; NULL if none uses it
static const ast_symbol* declared_before(const codegen_options* options, size_t k,
                                         const ast_symbol* symbol, size_t* index)
{
    for (size_t j = 0; j < k; ++j) {
        const ast_symbol* found = (const ast_symbol*)
            symtab_find(&options->progs[j]->analysis.symbols.table, symbol->key);
        if (found) {
            *index = j;
            return found;
        }
    }
    return NULL;
}


// The variables of all the programs of a complex, each once, as they are
// shared: their declarations, or with 'clr' what CLR does to them. An array
// must have the same number of indices in all of them
static void put_complex_variables(char_buffer* out, const codegen_options* options, bool clr)
{
    for (size_t k = 0; k < options->prog_count; ++k) {
        generator g;
        begin_generator(&g, options->progs[k], "", options);
        cbuf_ostream(&g.out, out);
        for (const ast_symbol* symbol = g.prog->analysis.symbols.first; symbol;
             symbol = symbol->next) {
            size_t j = 0;
            const ast_symbol* before = declared_before(options, k, symbol, &j);
            if (!before) {
                if (clr) {
                    put_clr_variable(&g, symbol);
                } else {
                    put_variable_decl(&g, symbol);
                }
            } else if (!clr && before->dimensions != symbol->dimensions) {
                const ast_expr* use = symbol->first_use;
                begin_error(&g, use->line, use->source_pos);
                msg_print("$R() has $N indices here, but $N in $Z, which shares its variables",
                          use->src.varref.used_name->text, symbol->dimensions,
                          before->dimensions, ast_prog_file(options->progs[j]));
                end_error();
            }
        }
    }
}


// Write the C code of the program complex of 'options': the programs that
// LOAD loads, as they are found while compiling, with the program itself
// first. Each program is a function that runs it from its first line, and
// returns the index of the program that it loads, or -1 at its end; main()
// runs them in turn. The variables, b_clr() and b_args() are shared, as
// LOAD keeps the variables; the rest of a program has its number in its
// names, as b_data2
static void generate_complex(char_buffer* out, const codegen_options* options)
{
    size_t begin = cbuf_len(out);
    bool c_lines = options->c_file != NULL;
    char_buffer inits;
    cbuf_init(&inits, 0);

    // --args: the variables in any of the programs; if one has its own
    // AR$(), none gets the arguments
    const ast_symbol* arg_count = NULL;
    const ast_symbol* arg_strings = NULL;
    bool args_off = false;
    for (size_t k = 0; k < options->prog_count; ++k) {
        generator g;
        begin_generator(&g, options->progs[k], "", options);
        find_args(&g, options->args, options->args_given);
        if (options->args && !g.arg_count && !g.arg_strings) {
            args_off = args_off || find_symbol(&g, options->args, v_string_array) != NULL;
        }
        arg_count = arg_count ? arg_count : g.arg_count;
        arg_strings = arg_strings ? arg_strings : g.arg_strings;
    }
    if (args_off) {
        arg_count = NULL;
        arg_strings = NULL;
    }

    // The shared part first: it finds errors in the variables
    char_buffer* body = &compiler.codegen.body;
    cbuf_clear(body);
    put_complex_variables(body, options, false);

    ostream o;
    cbuf_ostream(&o, out);
    oputz(&o, "\n\n");
    generator top;
    begin_generator(&top, options->progs[0], "", options);
    top.arg_count = arg_count;
    top.arg_strings = arg_strings;
    cbuf_ostream(&top.out, out);
    if (c_lines) {
        put_c_line(&top, out, begin, options);
    }
    oputz(&top.out, "// The variables of all the programs\n\n");
    oputr(&top.out, cbuf_getr(body));
    put_args(&top);
    oputz(&top.out, "\n\nstatic void b_clr(void)\n{\n");
    put_complex_variables(out, options, true);
    put_clr_end(&top);

    bool open_used = false;
    for (size_t k = 0; k < options->prog_count; ++k) {
        digit_buffer digits;
        const char* sfx = uint_to_dec(&digits, k + 1);
        generator g;
        begin_generator(&g, options->progs[k], sfx, options);
        g.arg_count = arg_count;
        g.arg_strings = arg_strings;
        codegen_options own = *options;
        own.bas_file = options->bas_files ? options->bas_files[k] : NULL;
        cbuf_ostream(&g.out, &compiler.codegen.body);
        first_pass(&g);
        open_used = open_used || g.open_used;

        cbuf_ostream(&g.out, out);
        oprint(&g.out, "\n\n// The program $Z\n\n", ast_prog_file(g.prog));
        put_constants(&g, false);
        put_frames(&g);
        put_data(&g);
        put_listing(&g);
        put_program(&g);
        oputr(&g.out, cbuf_getr(&compiler.codegen.functions));
        cbuf_ostream(&g.out, &inits);
        put_constants(&g, true);

        cbuf_ostream(&g.out, out);
        oprint(&g.out, "\n\nstatic int b_run$Z(void)\n{\n", sfx);
        if (g.dispatch) {
            oputz(&g.out, "    int b_point;\n");
        }
        if (g.truth_used) {
            oputz(&g.out, "    int b_true;\n");
        }
        if (g.value_used) {
            oputz(&g.out, "    floating b_value;\n");
        }
        if (g.prog->analysis.data.count > 0) {
            oprint(&g.out, "    rt_data(b_data$Z, $N);\n", sfx, g.prog->analysis.data.count);
        } else {
            oputz(&g.out, "    rt_data(NULL, 0);\n");
        }
        // The functions of DEF FN of another program are not this one's
        for (const ast_symbol* symbol = g.prog->analysis.symbols.first; symbol;
             symbol = symbol->next) {
            if (symbol->type == v_FN) {
                oprint(&g.out, "    b_fd_$R = 0;\n", symbol->normalized->text);
            }
        }
        oputc(&g.out, '\n');
        second_pass(&g, out, begin, &own);
        if (g.end_used) {
            oputz(&g.out, "b_end:\n");
        }
        oputz(&g.out, "    return -1;\n}\n");
    }

    if (open_used) {
        put_embedded(&top, options->disks);
    }
    put_roms_data(&top, options);
    oputz(&top.out, "\n\nint main(int argc, char* argv[])\n{\n    int b_prog = 0;\n");
    oputz(&top.out, "    rt_init(argc, argv);\n");
    put_roms_call(&top, options);
    if (options->debug) {
        oputz(&top.out, "    rt_debug();\n");
    }
    if (open_used) {
        put_disks(&top, options->disks);
    }
    oputr(&top.out, cbuf_getr(&inits));
    if (arg_count || arg_strings) {
        oputz(&top.out, "    b_args();\n");
    }
    oputz(&top.out, "    while (b_prog >= 0) {\n        switch (b_prog) {\n");
    for (size_t k = 0; k < options->prog_count; ++k) {
        oprint(&top.out, "            case $N: b_prog = b_run$N(); break;\n", k, k + 1);
    }
    oputz(&top.out, "            default: b_prog = -1; break;\n        }\n    }\n"
                    "    return rt_end();\n}\n");
    cbuf_free(&inits);
}
