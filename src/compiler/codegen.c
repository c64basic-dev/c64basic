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
#include <string.h>


// Marks a line of the program in the code of the blocks. Control characters
// are never written as they are in the code, so it cannot be mistaken
#define LINE_MARK '\x01'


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
static void put_array_call(generator* g, const ast_expr* expr, const char* function)
{
    const ast_symbol* symbol = expr->analysis.symbol;
    if (expr->src.varref.type != v_float_array || !symbol) {
        unsupported_expr(g, expr);
    }
    if (expr->arguments.count != symbol->dimensions) {
        begin_error(g, expr->line, expr->source_pos);
        msg_print("$R() with $N indices here, but $N in line $L, is not supported by the "
                  "compiler yet", expr->src.varref.used_name->text, expr->arguments.count,
                  symbol->dimensions, symbol->first_use->line->lineno);
        end_error();
    }
    oprint(&g->out, "$Z(&b_a_$R, (const floating[]){", function, symbol->normalized->text);
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        if (i > 0) {
            oputz(&g->out, ", ");
        }
        put_expr(g, expr->arguments.items[i]);
    }
    oprint(&g->out, "}, $L)", expr->line->lineno);
}


// A pointer to the element of 'expr', an e_varref with indices
static void put_element(generator* g, const ast_expr* expr)
{
    put_array_call(g, expr, "rt_elem");
}


// The variable of 'expr', an e_varref: a simple variable or an element of an
// array
static void put_variable(generator* g, const ast_expr* expr)
{
    const ast_symbol* symbol = expr->analysis.symbol;
    if (expr->arguments.count > 0) {
        oputz(&g->out, "(*");
        put_element(g, expr);
        oputc(&g->out, ')');
        return;
    }
    if (expr->src.varref.type != v_float || !symbol) {
        unsupported_expr(g, expr);
    }
    oprint(&g->out, "b_f_$R", symbol->normalized->text);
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
        default:    return NULL;
    }
}


// Whether the function of 'tag' may stop with an error, and so takes the line
static bool takes_line(expr_tag tag)
{
    return tag == e_EXP || tag == e_LOG || tag == e_SQR;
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
        default:
            return is_comparison(expr->tag);
    }
}


// 'expr' as a condition in C, without -1 or 0: "a < b" for a comparison,
// '&', '|' and '!' for AND, OR and NOT of truths, and "x != 0" for anything
// else, as the condition of IF. Not "&&" and "||", as they would leave out
// the right side, which may have an effect, as RND does
static void put_condition(generator* g, const ast_expr* expr)
{
    if (is_comparison(expr->tag)) {
        put_expr(g, expr->arguments.items[0]);
        oprint(&g->out, " $Z ", binary_operator(expr->tag));
        put_expr(g, expr->arguments.items[1]);
    } else if ((expr->tag == e_AND || expr->tag == e_OR) && is_truth(expr)) {
        oputc(&g->out, '(');
        put_condition(g, expr->arguments.items[0]);
        oprint(&g->out, ") $Z (", expr->tag == e_AND ? "&" : "|");
        put_condition(g, expr->arguments.items[1]);
        oputc(&g->out, ')');
    } else if (expr->tag == e_NOT && is_truth(expr)) {
        oputz(&g->out, "!(");
        put_condition(g, expr->arguments.items[0]);
        oputc(&g->out, ')');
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
    const char* function = math_function(expr->tag);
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
        case e_FRE:
        case e_POS:
            // The argument is of any type; a string literal does nothing
            oprint(&g->out, "$Z(", expr->tag == e_FRE ? "rt_fre" : "rt_pos");
            if (expr->arguments.items[0]->tag == e_string) {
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


// PRINT. Numbers, string literals, ';', ',', TAB( and SPC( so far. As on the
// C64, a newline ends it unless the last item is ';', ',', TAB( or SPC(
static void put_PRINT(generator* g, const ast_stmt* stmt)
{
    bool newline = true;
    for (size_t i = 0; i < stmt->param.count; ++i) {
        const ast_expr* item = stmt->param.items[i];
        newline = true;
        if (item->tag == e_semicolon) {
            newline = false;
        } else if (item->tag == e_comma) {
            newline = false;
            oputz(&g->out, "    print_comma(&std_output);\n");
        } else if (item->tag == e_TAB || item->tag == e_SPC) {
            newline = false;
            oprint(&g->out, "    $Z(", item->tag == e_TAB ? "rt_tab" : "rt_spc");
            put_expr(g, item->arguments.items[0]);
            oprint(&g->out, ", $L);\n", item->line->lineno);
        } else if (item->tag == e_string) {
            oputz(&g->out, "    oputz(&std_output, ");
            put_string_literal(g, item->known.string.value);
            oputz(&g->out, ");\n");
        } else if (item->result == r_number) {
            oputz(&g->out, "    print_number(&std_output, ");
            put_expr(g, item);
            oputz(&g->out, ");\n");
        } else {
            unsupported_expr(g, item);
        }
    }
    if (newline) {
        oputz(&g->out, "    print_newline(&std_output);\n");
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


// A statement other than the last of its block, or the part of the last that
// is done before the jump
static void put_stmt(generator* g, const ast_stmt* stmt, const ast_basic_block* block)
{
    switch (stmt->tag) {
        case s_nop:
        case s_DATA:
            break;
        case s_LET:
            if (stmt->param.items[0]->arguments.count > 0) {
                // As on the C64, the element is found before the value
                // is computed, so an error in its index comes first
                oputz(&g->out, "    {\n        floating* b_element = ");
                put_element(g, stmt->param.items[0]);
                oputz(&g->out, ";\n        *b_element = ");
                put_expr(g, stmt->param.items[1]);
                oputz(&g->out, ";\n    }\n");
                break;
            }
            oputz(&g->out, "    ");
            put_variable(g, stmt->param.items[0]);
            oputz(&g->out, " = ");
            put_expr(g, stmt->param.items[1]);
            oputz(&g->out, ";\n");
            break;
        case s_DIM:
            // A simple variable in DIM only makes it exist, as it does
            for (size_t i = 0; i < stmt->param.count; ++i) {
                const ast_expr* array = stmt->param.items[i];
                if (array->arguments.count == 0) {
                    continue;
                }
                oputz(&g->out, "    ");
                put_array_call(g, array, "rt_dim");
                oputz(&g->out, ";\n");
            }
            break;
        case s_PRINT:
            put_PRINT(g, stmt);
            break;
        case s_FOR:
            // As on the C64, the variable first, then TO and STEP
            oputz(&g->out, "    ");
            put_variable(g, stmt->param.items[0]);
            oputz(&g->out, " = ");
            put_expr(g, stmt->param.items[1]);
            oputz(&g->out, ";\n    {\n        floating b_limit = ");
            put_expr(g, stmt->param.items[2]);
            oputz(&g->out, ";\n        floating b_step = ");
            if (stmt->param.count > 3) {
                put_expr(g, stmt->param.items[3]);
            } else {
                oputz(&g->out, "1.0");
            }
            oputz(&g->out, ";\n        rt_for(&");
            put_variable(g, stmt->param.items[0]);
            oprint(&g->out, ", b_limit, b_step, $N);\n    }\n", point_of(g, &block->edges[0]));
            break;
        case s_NEXT:
            g->dispatch = true;
            if (stmt->param.count == 0) {
                oprint(&g->out, "    b_point = rt_next(NULL, $L);\n"
                       "    if (b_point >= 0) goto b_dispatch;\n", stmt->line->lineno);
            }
            for (size_t i = 0; i < stmt->param.count; ++i) {
                oputz(&g->out, "    b_point = rt_next(&");
                put_variable(g, stmt->param.items[i]);
                oprint(&g->out, ", $L);\n    if (b_point >= 0) goto b_dispatch;\n",
                       stmt->line->lineno);
            }
            break;
        case s_GOSUB:
            oprint(&g->out, "    rt_gosub($N);\n", point_of(g, &block->edges[1]));
            break;
        case s_RETURN:
            g->dispatch = true;
            oprint(&g->out, "    b_point = rt_return($L);\n    goto b_dispatch;\n",
                   stmt->line->lineno);
            break;
        case s_STOP:
            oprint(&g->out, "    rt_stop($L);\n", stmt->line->lineno);
            break;
        case s_CLR:
        case s_RUN:
            // RUN is CLR and a jump to its line, or to the beginning
            g->clr_used = true;
            oputz(&g->out, "    b_clr();\n");
            break;
        case s_IF:
        case s_GOTO:
        case s_ON_GOTO:
        case s_ON_GOSUB:
        case s_END:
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


// IF at the end of 'block': its condition and the jumps to the body and to
// the next line, without a jump where it goes on to the next block
static void put_if(generator* g, const ast_basic_block* block, const ast_stmt* stmt)
{
    const ast_edge* if_true = &block->edges[0];
    const ast_edge* if_false = &block->edges[1];
    oputz(&g->out, "    if (");
    if (!goes_on(block, if_true)) {
        put_condition(g, stmt->param.items[0]);
        oputz(&g->out, ") ");
        put_jump(g, block, if_true, stmt);
        oputz(&g->out, "    ");
        put_jump(g, block, if_false, stmt);
    } else if (!goes_on(block, if_false)) {
        oputz(&g->out, "!(");
        put_condition(g, stmt->param.items[0]);
        oputz(&g->out, ")) ");
        put_jump(g, block, if_false, stmt);
    } else {
        put_condition(g, stmt->param.items[0]);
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
    oputz(&g->out, "    switch (rt_on(");
    put_expr(g, stmt->param.items[0]);
    oprint(&g->out, ", $L)) {\n", stmt->line->lineno);
    for (size_t i = 0; i < targets; ++i) {
        const ast_edge* edge = &block->edges[i];
        oprint(&g->out, "        case $N: ", i + 1);
        if (gosub && edge->kind != edge_error) {
            oprint(&g->out, "rt_gosub($N); ", point_of(g, after));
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
            case edge_exit:
            case edge_error:
                oputz(&g->out, "    ");
                put_jump(g, block, edge, last);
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
        put_stmt(g, stmt, block);
    }
    put_jumps(g, block);
}


//=============================================================================
//  Program
//=============================================================================

// The variables
static void put_variables(generator* g)
{
    for (const ast_symbol* symbol = g->prog->analysis.symbols.first; symbol;
         symbol = symbol->next) {
        const ast_expr* use = symbol->first_use;
        if (symbol->type == v_float_array) {
            oprint(&g->out, "static rt_array b_a_$R = { ", symbol->normalized->text);
            put_string_literal(g, use->src.varref.used_name->text);
            oprint(&g->out, ", $N, NULL, NULL };\n", symbol->dimensions);
            continue;
        }
        if (symbol->type != v_float) {
            begin_error(g, use->line, use->source_pos);
            msg_print("$R$Z is not supported by the compiler yet: only floating point "
                      "variables and arrays are", use->src.varref.used_name->text,
                      ast_type_suffix(symbol->type));
            end_error();
        }
        oprint(&g->out, "static floating b_f_$R;\n", symbol->normalized->text);
    }
}


// The function of CLR, also called by RUN: all variables are 0 again, and
// the run-time state is cleared
static void put_clr(generator* g)
{
    oputz(&g->out, "\n\nstatic void b_clr(void)\n{\n");
    for (const ast_symbol* symbol = g->prog->analysis.symbols.first; symbol;
         symbol = symbol->next) {
        if (symbol->type == v_float_array) {
            oprint(&g->out, "    rt_clr_array(&b_a_$R);\n", symbol->normalized->text);
        } else {
            oprint(&g->out, "    b_f_$R = 0.0;\n", symbol->normalized->text);
        }
    }
    oputz(&g->out, "    rt_clr();\n}\n");
}


// Write the C code of 'prog'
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


// Write the C code of 'prog'
void generate_c(char_buffer* out, const ast_prog* prog, const codegen_options* options)
{
    char_buffer* body = &compiler.codegen.body;
    cbuf_clear(body);
    size_t begin = cbuf_len(out);
    bool c_lines = options && options->c_file;

    generator g;
    g.prog = prog;
    g.cfg = &prog->analysis.cfg;
    if (compiler.codegen.cap < g.cfg->count) {
        xfree(compiler.codegen.labelled);
        compiler.codegen.cap = g.cfg->count;
        compiler.codegen.labelled = xmalloc_array(bool, g.cfg->count);
    }
    g.labelled = compiler.codegen.labelled;
    for (size_t n = 0; n < g.cfg->count; ++n) {
        g.labelled[n] = false;
    }
    g.end_used = false;
    g.dispatch = false;
    g.end_point = false;
    g.clr_used = false;
    for (size_t n = 0; n < g.cfg->count; ++n) {
        if (g.cfg->blocks[n]->return_point_of) {
            g.labelled[n] = true;
        }
    }

    // The variables and blocks first, as they find the errors, and the blocks
    // decide which labels are used. Nothing goes to 'out' before that
    cbuf_ostream(&g.out, body);
    put_variables(&g);
    for (size_t n = 0; n < g.cfg->count; ++n) {
        const ast_basic_block* block = g.cfg->blocks[n];
        put_block(&g, block);
        oputc(&g.out, '\n');
    }

    cbuf_ostream(&g.out, out);
    oputz(&g.out, "\n\n");
    if (c_lines) {
        put_c_line(&g, out, begin, options);
    }
    oprint(&g.out, "// The program $Z\n\n", ast_prog_file(prog));
    put_variables(&g);
    if (g.clr_used) {
        put_clr(&g);
    }
    oputz(&g.out, "\n\nint main(int argc, char* argv[])\n{\n");
    if (g.dispatch) {
        oputz(&g.out, "    int b_point;\n");
    }
    oputz(&g.out, "    rt_init(argc, argv);\n\n");

    // The blocks again, now with the labels that are used
    // PERF: generating twice is simple, but could be avoided by writing the
    //       labels in a pass over the edges first
    cbuf_clear(body);
    cbuf_ostream(&g.out, body);
    for (size_t n = 0; n < g.cfg->count; ++n) {
        const ast_basic_block* block = g.cfg->blocks[n];
        if (g.labelled[n]) {
            oprint(&g.out, "b_B$N:\n", n);
        }
        put_block(&g, block);
        oputc(&g.out, '\n');
    }
    cbuf_ostream(&g.out, out);
    if (put_body(&g, cbuf_getr(body), options) && c_lines) {
        put_c_line(&g, out, begin, options);
    }

    if (g.dispatch) {
        oputz(&g.out, "b_dispatch:\n    switch (b_point) {\n");
        for (size_t n = 0; n < g.cfg->count; ++n) {
            if (g.cfg->blocks[n]->return_point_of) {
                oprint(&g.out, "        case $N: goto b_B$N;\n", n, n);
            }
        }
        if (g.end_point) {
            oprint(&g.out, "        case $N: goto b_end;\n", g.cfg->count);
        }
        oputz(&g.out, "    }\n    rt_error(NO_LINE_NUMBER, \"Bad point in the dispatch\");\n\n");
    }
    if (g.end_used) {
        oputz(&g.out, "b_end:\n");
    }
    oputz(&g.out, "    return rt_end();\n}\n");
}
