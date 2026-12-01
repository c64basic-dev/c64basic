#include <ast/debug.h>
#include <ast/types.h>
#include <common.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>


// Internal name of a statement tag
const char* s_name(statement_tag tag)
{
    switch (tag) {
        case s_undefined: return "(undefined)";
        case s_fatal    : return "fatal";
        case s_nop      : return "nop";
        case s_CLOSE    : return "CLOSE";
        case s_CLR      : return "CLR";
        case s_CMD      : return "CMD";
        case s_CONT     : return "CONT";
        case s_DEF      : return "DEF";
        case s_DATA     : return "DATA";
        case s_DIM      : return "DIM";
        case s_END      : return "END";
        case s_FOR      : return "FOR";
        case s_GET      : return "GET";
        case s_GET_hash : return "GET#";
        case s_GOSUB    : return "GOSUB";
        case s_GOTO     : return "GOTO";
        case s_IF       : return "IF";
        case s_INPUT    : return "INPUT";
        case s_INPUT_hash: return "INPUT#";
        case s_LET      : return "LET";
        case s_LIST     : return "LIST";
        case s_LOAD     : return "LOAD";
        case s_NEW      : return "NEW";
        case s_NEXT     : return "NEXT";
        case s_ON_GOSUB : return "ON_GOSUB";
        case s_ON_GOTO  : return "ON_GOTO";
        case s_OPEN     : return "OPEN";
        case s_POKE     : return "POKE";
        case s_PRINT    : return "PRINT";
        case s_PRINT_hash: return "PRINT#";
        case s_READ     : return "READ";
        case s_RESTORE  : return "RESTORE";
        case s_RETURN   : return "RETURN";
        case s_RUN      : return "RUN";
        case s_SAVE     : return "SAVE";
        case s_STOP     : return "STOP";
        case s_SYS      : return "SYS";
        case s_VERIFY   : return "VERIFY";
        case s_WAIT     : return "WAIT";
        default         : return "(bad)";
    }
}


// Internal name of a expression tag
const char* e_name(expr_tag tag)
{
    switch (tag) {
        case e_undefined: return "(undefined)";
        case e_lineno   : return "lineno";
        case e_varref   : return "varref";
        case e_number   : return "number";
        case e_string   : return "string";
        case e_unary_plus : return "unary_plus";
        case e_unary_minus: return "unary_minus";
        case e_NOT      : return "NOT";
        case e_power    : return "power";
        case e_mul      : return "mul";
        case e_div      : return "div";
        case e_add      : return "add";
        case e_concat   : return "concat";
        case e_sub      : return "sub";
        case e_eq       : return "eq";
        case e_ne       : return "ne";
        case e_lt       : return "lt";
        case e_le       : return "le";
        case e_gt       : return "gt";
        case e_ge       : return "ge";
        case e_always_true: return "always_true";
        case e_AND      : return "AND";
        case e_OR       : return "OR";
        case e_FN       : return "FN";
        case e_semicolon: return "semicolon";
        case e_comma    : return "comma";
        case e_TAB      : return "TAB";
        case e_SPC      : return "SPC";
        case e_ABS       : return "ABS";
        case e_ASC       : return "ASC";
        case e_ATN       : return "ATN";
        case e_CHR_dollar: return "CHR$";
        case e_COS       : return "COS";
        case e_EXP       : return "EXP";
        case e_FRE       : return "FRE";
        case e_INT       : return "INT";
        case e_LEFT_dollar: return "LEFT$";
        case e_LEN       : return "LEN";
        case e_LOG       : return "LOG";
        case e_MID_dollar: return "MID$";
        case e_PEEK      : return "PEEK";
        case e_POS       : return "POS";
        case e_RIGHT_dollar: return "RIGHT$";
        case e_RND       : return "RND";
        case e_SGN       : return "SGN";
        case e_SIN       : return "SIN";
        case e_SQR       : return "SQR";
        case e_STR_dollar: return "STR$";
        case e_TAN       : return "TAN";
        case e_USR       : return "USR";
        case e_VAL       : return "VAL";
        default         : return "(bad)";
    }
}


// Internal name of a result type
const char* r_name(result_type type)
{
    switch (type) {
        case r_undefined: return "(undefined)";
        case r_lineno   : return "lineno";
        case r_string   : return "string";
        case r_number   : return "number";
        default         : return "(bad)";
    }
}


// Internal name of a variable reference type
const char* v_name(varref_type type)
{
    switch (type) {
        case v_undefined    : return "(undefined)";
        case v_float        : return "float";
        case v_integer      : return "integer";
        case v_string       : return "string";
        case v_float_array  : return "float_array";
        case v_integer_array: return "integer_array";
        case v_string_array : return "string_array";
        default             : return "(bad)";
    }
}


static void dump_expr(char_buffer* out, const ast_expr* expr);


// Writes the elements of 'array' separated by ", " and enclosed in "(...)",
// or nothing if it is empty
static void dump_arguments(char_buffer* out, const ast_expr_array* array)
{
    if (array->count == 0) {
        return;
    }
    cbuf_putc(out, '(');
    for (size_t i = 0; i < array->count; ++i) {
        if (i > 0) {
            cbuf_putz(out, ", ");
        }
        dump_expr(out, array->elements[i]);
    }
    cbuf_putc(out, ')');
}


// Writes a line number as #number, or #max for the highest possible
static void dump_lineno(char_buffer* out, line_number lineno)
{
    cbuf_putc(out, '#');
    if (lineno == NO_LINE_NUMBER - 1) {
        cbuf_putz(out, "max");
    } else {
        digit_buffer buf;
        cbuf_putz(out, uint_to_dec(&buf, lineno));
    }
}


// Writes a variable as used in the source, with the suffix of its type
static void dump_varref(char_buffer* out, const ast_expr* expr)
{
    cbuf_putr(out, expr->u.varref.used_name->text);
    switch (expr->u.varref.type) {
        case v_integer:
        case v_integer_array:
            cbuf_putc(out, '%');
            break;
        case v_string:
        case v_string_array:
            cbuf_putc(out, '$');
            break;
        default:
            break;
    }
}


// Writes a number, as an integer if it has an integer value
static void dump_number(char_buffer* out, const ast_expr_if_number* number)
{
    digit_buffer buf;
    if (number->int_val.good && number->int_val.got_value) {
        cbuf_putz(out, int_to_dec(&buf, number->int_val.value));
    } else {
        cbuf_putz(out, float_to_dec(&buf, number->value));
    }
}


// Writes 'expr' in the compact form described at ast_dump_line()
static void dump_expr(char_buffer* out, const ast_expr* expr)
{
    switch (expr->tag) {
        case e_lineno:
            dump_lineno(out, expr->u.lineno);
            return;
        case e_varref:
            dump_varref(out, expr);
            break;
        case e_number:
            dump_number(out, &expr->u.number);
            break;
        case e_string:
            cbuf_putc(out, '"');
            if (expr->u.string.got_value) {
                cbuf_putr(out, expr->u.string.value);
            }
            cbuf_putc(out, '"');
            break;
        case e_FN:
            cbuf_putz(out, "FN ");
            dump_varref(out, expr);
            break;
        default:
            cbuf_putz(out, e_name(expr->tag));
            break;
    }
    dump_arguments(out, &expr->arguments);
}


// Writes the items of DATA in "(...)": the text in quotes, followed by
// =number if the item can be read into a numeric variable
static void dump_data(char_buffer* out, const ast_data_list* list)
{
    cbuf_putc(out, '(');
    for (size_t i = 0; i < list->count; ++i) {
        const ast_data_item* item = &list->items[i];
        if (i > 0) {
            cbuf_putz(out, ", ");
        }
        cbuf_putc(out, '"');
        cbuf_putr(out, item->text);
        cbuf_putc(out, '"');
        if (item->is_number) {
            cbuf_putc(out, '=');
            dump_number(out, &item->number);
        }
    }
    cbuf_putc(out, ')');
}


// Writes the statements of 'list' separated by ": ". The body of IF follows
// it in "{...}", and the items of DATA as written by dump_data()
static void dump_statements(char_buffer* out, const ast_statement_list* list)
{
    for (const ast_statement* stmt = list->first; stmt; stmt = stmt->next) {
        if (stmt != list->first) {
            cbuf_putz(out, ": ");
        }
        cbuf_putz(out, s_name(stmt->tag));
        dump_arguments(out, &stmt->param);
        if (stmt->tag == s_IF) {
            cbuf_putz(out, " {");
            dump_statements(out, &stmt->u.body);
            cbuf_putc(out, '}');
        } else if (stmt->tag == s_DATA) {
            dump_data(out, &stmt->u.data);
        }
    }
}


// Writes 'line' in a compact form, mainly for tests: the line number, if any,
// then the statements separated by ": ". A statement or an expression node is
// its name followed by its parameters or sub-expressions in "(...)"; variables
// are written as used, with '%' or '$' and indices; numbers as values; strings
// in quotes; line numbers as #number; the body of IF in "{...}"; the items
// of DATA as written by dump_data(). Eg.
// "10 LET(A, add(B%(1), 2)): IF(lt(A, 3)) {GOTO(#10)}"
void ast_dump_line(char_buffer* out, const ast_line* line)
{
    if (line->lineno != NO_LINE_NUMBER) {
        digit_buffer buf;
        cbuf_putz(out, uint_to_dec(&buf, line->lineno));
        if (line->statements.first) {
            cbuf_putc(out, ' ');
        }
    }
    dump_statements(out, &line->statements);
}


// Writes the line numbers in 'list' that a statement jumps to, and that do
// not exist, each preceded by " #"
static void dump_missing(char_buffer* out, const ast_statement_list* list)
{
    for (const ast_statement* stmt = list->first; stmt; stmt = stmt->next) {
        if (stmt->tag != s_LIST) {
            for (size_t i = 0; i < stmt->param.count; ++i) {
                const ast_expr* expr = stmt->param.elements[i];
                if (expr->tag == e_lineno && !expr->analysis.target) {
                    cbuf_putc(out, ' ');
                    dump_lineno(out, expr->u.lineno);
                }
            }
        }
        if (stmt->tag == s_IF) {
            dump_missing(out, &stmt->u.body);
        }
    }
}


// Writes the results of the analysis of 'line' in "[...]": how many jumps go
// to it, and the line numbers it jumps to that do not exist
static void dump_line_analysis(char_buffer* out, const ast_line* line)
{
    char_buffer missing;
    cbuf_init(&missing, 0);
    dump_missing(&missing, &line->statements);
    if (line->analysis.references > 0 || cbuf_len(&missing) > 0) {
        cbuf_putz(out, "  [");
        if (line->analysis.references > 0) {
            digit_buffer buf;
            cbuf_putz(out, "jumped to ");
            cbuf_putz(out, uint_to_dec(&buf, line->analysis.references));
            cbuf_putz(out, line->analysis.references == 1 ? " time" : " times");
        }
        if (cbuf_len(&missing) > 0) {
            if (line->analysis.references > 0) {
                cbuf_putz(out, ", ");
            }
            cbuf_putz(out, "missing");
            cbuf_putr(out, cbuf_getr(&missing));
        }
        cbuf_putc(out, ']');
    }
    cbuf_free(&missing);
}


// Writes 'program': a heading with its name and the path it was read from,
// then its lines as written by ast_dump_line(), each on a line of its own.
// With 'analysis', each line is followed by what dump_line_analysis()
// writes, and the program by its DATA items, each with the line it is on
void ast_dump_program(char_buffer* out, const ast_program* program, bool analysis)
{
    cbuf_putz(out, "PROGRAM ");
    cbuf_putz(out, program->name ? program->name->text.str : "(no name)");
    if (program->open_path) {
        cbuf_putz(out, " from ");
        cbuf_putz(out, program->open_path->text.str);
    }
    cbuf_putc(out, '\n');
    for (size_t i = 0; i < program->lines.size; ++i) {
        const ast_line* line = program->lines.array[i];
        ast_dump_line(out, line);
        if (analysis) {
            dump_line_analysis(out, line);
        }
        cbuf_putc(out, '\n');
    }
    if (analysis) {
        digit_buffer buf;
        cbuf_putz(out, "DATA");
        for (size_t i = 0; i < program->analysis.data.count; ++i) {
            const ast_data_ref* ref = &program->analysis.data.refs[i];
            cbuf_putz(out, i == 0 ? " \"" : ", \"");
            cbuf_putr(out, ref->item->text);
            cbuf_putz(out, "\" in ");
            cbuf_putz(out, uint_to_dec(&buf, ref->line->lineno));
        }
        cbuf_putc(out, '\n');
    }
}


// Writes 'complex': its primary program first, then the others in order of
// the path they were read from, each as written by ast_dump_program()
void ast_dump_complex(char_buffer* out, const ast_complex* complex, bool analysis)
{
    if (complex->primary) {
        ast_dump_program(out, complex->primary, analysis);
    }
    symtab_entry* slots = symtab_enumerate(&complex->programs);
    for (size_t i = 0; i < symtab_count(&complex->programs); ++i) {
        const ast_program* program = (const ast_program*)slots[i].value;
        if (program != complex->primary) {
            ast_dump_program(out, program, analysis);
        }
    }
    xfree(slots);
}


//=============================================================================
//  Tree form
//=============================================================================

// State of a tree dump
typedef struct {
    ostream out;
    size_t  level;      // Depth of the node being written
    bool    analysis;
} tree_dump;


// Start a line of the tree, indented by its depth
static void tree_indent(tree_dump* t)
{
    for (size_t i = 0; i < t->level; ++i) {
        oputz(&t->out, "    ");
    }
}


// Writes the lower and upper limit of a range as [min..max], where 'none'
// stands for no limit
static void tree_range(tree_dump* t, integer min, integer max, integer none_min,
                       integer none_max)
{
    oputc(&t->out, '[');
    if (min == none_min) {
        oputz(&t->out, "unlimited");
    } else {
        oprint(&t->out, "$I", min);
    }
    oputz(&t->out, "..");
    if (max == none_max) {
        oputz(&t->out, "unlimited");
    } else {
        oprint(&t->out, "$I", max);
    }
    oputc(&t->out, ']');
}


// Writes a size range as [min..max], or [min..] if 'max' is SIZE_MAX
static void tree_size_range(tree_dump* t, size_t min, size_t max)
{
    if (max == SIZE_MAX) {
        oprint(&t->out, "[$N..]", min);
    } else {
        oprint(&t->out, "[$N..$N]", min, max);
    }
}


// Writes what is known about a number
static void tree_number(tree_dump* t, const ast_expr_if_number* number)
{
    if (!number->got_value) {
        oputz(&t->out, " floating");
        return;
    }
    oprint(&t->out, " floating=$F", number->value);
    if (number->int_val.good) {
        if (number->int_val.got_value) {
            oprint(&t->out, " integer=$I", number->int_val.value);
        } else {
            oputz(&t->out, " integer=?");
        }
        oputz(&t->out, " range=");
        tree_range(t, number->int_val.min_value, number->int_val.max_value,
                   INT64_MIN, INT64_MAX);
    }
}


// Writes what is known about a string
static void tree_string(tree_dump* t, const ast_expr_if_string* string)
{
    if (string->got_value) {
        oprint(&t->out, " value=\"$R\"", string->value);
    }
    oputz(&t->out, " codes=");
    tree_size_range(t, string->min_codes, string->max_codes);
    oputz(&t->out, " units=");
    tree_size_range(t, string->min_units, string->max_units);
}


// Writes 'expr' and its sub-expressions, one level deeper than now. If
// 'jump' and the analysis is written, a line number tells whether it exists
static void tree_expr(tree_dump* t, const ast_expr* expr, bool jump)
{
    ++t->level;
    tree_indent(t);
    oprint(&t->out, "$Z: type=$Z", e_name(expr->tag), r_name(expr->result));
    switch (expr->tag) {
        case e_lineno:
            if (expr->u.lineno == NO_LINE_NUMBER) {
                oputz(&t->out, " (no line number)");
            } else {
                oprint(&t->out, " $L", expr->u.lineno);
            }
            if (t->analysis && jump) {
                oputz(&t->out, expr->analysis.target ? " (exists)" : " (missing)");
            }
            break;
        case e_varref:
        case e_FN:
            oprint(&t->out, " used_name=$R normalized_name=$R type=$Z",
                   expr->u.varref.used_name->text, expr->u.varref.normalized->text,
                   v_name(expr->u.varref.type));
            break;
        default:
            if (expr->result == r_number) {
                tree_number(t, &expr->u.number);
            } else if (expr->result == r_string) {
                tree_string(t, &expr->u.string);
            }
            break;
    }
    oputc(&t->out, '\n');
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        tree_expr(t, expr->arguments.elements[i], false);
    }
    --t->level;
}


// Writes the items of DATA, one level deeper than now
static void tree_data(tree_dump* t, const ast_data_list* list)
{
    ++t->level;
    for (size_t i = 0; i < list->count; ++i) {
        const ast_data_item* item = &list->items[i];
        tree_indent(t);
        oprint(&t->out, "text='$R' codes=$N", item->text, item->codes);
        if (item->is_number) {
            oprint(&t->out, " number=$F", item->number.value);
            if (item->number.int_val.good) {
                oprint(&t->out, " integer=$I", item->number.int_val.value);
            }
        }
        oputc(&t->out, '\n');
    }
    --t->level;
}


// Writes the statements of 'list' at the current depth, the body of IF two
// levels deeper
static void tree_statements(tree_dump* t, const ast_statement_list* list)
{
    for (const ast_statement* stmt = list->first; stmt; stmt = stmt->next) {
        tree_indent(t);
        oprint(&t->out, "Statement $Z\n", s_name(stmt->tag));
        bool jump = stmt->tag != s_LIST;
        for (size_t i = 0; i < stmt->param.count; ++i) {
            tree_expr(t, stmt->param.elements[i], jump);
        }
        if (stmt->tag == s_IF) {
            ++t->level;
            tree_indent(t);
            oputz(&t->out, "Body\n");
            ++t->level;
            tree_statements(t, &stmt->u.body);
            t->level -= 2;
        } else if (stmt->tag == s_DATA) {
            tree_data(t, &stmt->u.data);
        }
    }
}


// Writes a line: its line number, and with analysis how many jumps go to
// it, then its statements
static void tree_line(tree_dump* t, const ast_line* line)
{
    if (line->lineno != NO_LINE_NUMBER) {
        oprint(&t->out, "LINE $L", line->lineno);
    } else {
        oputz(&t->out, "LINE not present");
    }
    if (t->analysis && line->analysis.references > 0) {
        oprint(&t->out, " (jumped to $N $Z)", line->analysis.references,
               line->analysis.references == 1 ? "time" : "times");
    }
    oputc(&t->out, '\n');
    tree_statements(t, &line->statements);
}


// Writes a program: a heading, its lines, and with analysis its DATA items
static void tree_program(tree_dump* t, const ast_program* program)
{
    oprint(&t->out, "PROGRAM $Z", program->name ? program->name->text.str : "(no name)");
    if (program->open_path) {
        oprint(&t->out, " from $Z", program->open_path->text.str);
    }
    oputc(&t->out, '\n');
    for (size_t i = 0; i < program->lines.size; ++i) {
        tree_line(t, program->lines.array[i]);
    }
    if (t->analysis) {
        oputz(&t->out, "DATA\n");
        for (size_t i = 0; i < program->analysis.data.count; ++i) {
            const ast_data_ref* ref = &program->analysis.data.refs[i];
            oprint(&t->out, "    '$R' in $L\n", ref->item->text, ref->line->lineno);
        }
    }
}


// Set up a tree dump to 'out'
static void tree_begin(tree_dump* t, char_buffer* out, bool analysis)
{
    cbuf_ostream(&t->out, out);
    t->level = 0;
    t->analysis = analysis;
}


// Write a line as a tree
void ast_dump_line_tree(char_buffer* out, const ast_line* line, bool analysis)
{
    tree_dump t;
    tree_begin(&t, out, analysis);
    tree_line(&t, line);
}


// Write a program as a tree
void ast_dump_program_tree(char_buffer* out, const ast_program* program, bool analysis)
{
    tree_dump t;
    tree_begin(&t, out, analysis);
    tree_program(&t, program);
}


// Write a program complex as a tree: its primary program first, then the
// others in order of the path they were read from
void ast_dump_complex_tree(char_buffer* out, const ast_complex* complex, bool analysis)
{
    tree_dump t;
    tree_begin(&t, out, analysis);
    if (complex->primary) {
        tree_program(&t, complex->primary);
    }
    symtab_entry* slots = symtab_enumerate(&complex->programs);
    for (size_t i = 0; i < symtab_count(&complex->programs); ++i) {
        const ast_program* program = (const ast_program*)slots[i].value;
        if (program != complex->primary) {
            tree_program(&t, program);
        }
    }
    xfree(slots);
}
