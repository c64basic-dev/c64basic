#include <ast/debug.h>
#include <ast/info.h>
#include <ast/types.h>
#include <common.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>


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
        case v_FN           : return "FN";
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
        dump_expr(out, array->items[i]);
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
    cbuf_putr(out, expr->src.varref.used_name->text);
    cbuf_putz(out, ast_type_suffix(expr->src.varref.type));
}


// Writes a number, as an integer if it has an integer value
static void dump_number(char_buffer* out, const ast_known_number* number)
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
            dump_lineno(out, expr->src.lineno);
            return;
        case e_varref:
            dump_varref(out, expr);
            break;
        case e_number:
            dump_number(out, &expr->known.number);
            break;
        case e_string:
            cbuf_putc(out, '"');
            if (expr->known.string.got_value) {
                cbuf_putr(out, expr->known.string.value);
            }
            cbuf_putc(out, '"');
            break;
        case e_FN:
            cbuf_putz(out, "FN ");
            dump_varref(out, expr);
            break;
        default:
            cbuf_putz(out, ast_expr_name(expr->tag));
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
static void dump_stmts(char_buffer* out, const ast_stmt_list* list)
{
    for (const ast_stmt* stmt = list->first; stmt; stmt = stmt->next) {
        if (stmt != list->first) {
            cbuf_putz(out, ": ");
        }
        cbuf_putz(out, ast_stmt_name(stmt->tag));
        dump_arguments(out, &stmt->param);
        if (stmt->tag == s_IF) {
            cbuf_putz(out, " {");
            dump_stmts(out, &stmt->src.body);
            cbuf_putc(out, '}');
        } else if (stmt->tag == s_DATA) {
            dump_data(out, &stmt->src.data);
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
        if (line->stmts.first) {
            cbuf_putc(out, ' ');
        }
    }
    dump_stmts(out, &line->stmts);
}


// Writes the line numbers in 'list' that a statement jumps to, and that do
// not exist, each preceded by " #"
static void dump_missing(char_buffer* out, const ast_stmt_list* list)
{
    for (const ast_stmt* stmt = list->first; stmt; stmt = stmt->next) {
        if (stmt->tag != s_LIST) {
            for (size_t i = 0; i < stmt->param.count; ++i) {
                const ast_expr* expr = stmt->param.items[i];
                if (expr->tag == e_lineno && !expr->analysis.target) {
                    cbuf_putc(out, ' ');
                    dump_lineno(out, expr->src.lineno);
                }
            }
        }
        if (stmt->tag == s_IF) {
            dump_missing(out, &stmt->src.body);
        }
    }
}


// Writes the results of the analysis of 'line' in "[...]": how many jumps go
// to it, and the line numbers it jumps to that do not exist
static void dump_line_analysis(char_buffer* out, const ast_line* line)
{
    char_buffer missing;
    cbuf_init(&missing, 0);
    dump_missing(&missing, &line->stmts);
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


// Writes a symbol as its key and how it is used, eg. "A%( used 2 with 1 index"
// or "FN F used 3 defined 1"
static void dump_symbol(char_buffer* out, const ast_symbol* symbol)
{
    digit_buffer buf;
    cbuf_putr(out, symbol->key->text);
    cbuf_putz(out, " used ");
    cbuf_putz(out, uint_to_dec(&buf, symbol->uses));
    if (ast_is_array(symbol->type)) {
        cbuf_putz(out, " with ");
        cbuf_putz(out, uint_to_dec(&buf, symbol->dimensions));
        cbuf_putz(out, symbol->dimensions == 1 ? " index" : " indices");
    } else if (symbol->type == v_FN) {
        cbuf_putz(out, " defined ");
        cbuf_putz(out, uint_to_dec(&buf, symbol->definitions));
    }
    if (symbol->known.good) {
        // What analyse_integers() found, as [min..max] with no bound empty
        cbuf_putz(out, " integer [");
        if (symbol->known.min_value != INTEGER_MIN) {
            cbuf_putz(out, int_to_dec(&buf, symbol->known.min_value));
        }
        cbuf_putz(out, "..");
        if (symbol->known.max_value != INTEGER_MAX) {
            cbuf_putz(out, int_to_dec(&buf, symbol->known.max_value));
        }
        cbuf_putc(out, ']');
    }
}


// Writes 'prog': a heading with its name and the path it was read from,
// then its lines as written by ast_dump_line(), each on a line of its own.
// With 'analysis', each line is followed by what dump_line_analysis()
// writes, and the program by its DATA items, each with the line it is on,
// and, if resolve_variables() has found them, its symbols as written by
// dump_symbol(), in order of first use
void ast_dump_prog(char_buffer* out, const ast_prog* prog, bool analysis)
{
    cbuf_putz(out, "PROGRAM ");
    cbuf_putz(out, prog->name ? prog->name->text.str : "(no name)");
    if (prog->open_path) {
        cbuf_putz(out, " from ");
        cbuf_putz(out, prog->open_path->text.str);
    }
    cbuf_putc(out, '\n');
    for (size_t i = 0; i < prog->lines.count; ++i) {
        const ast_line* line = prog->lines.items[i];
        ast_dump_line(out, line);
        if (analysis) {
            dump_line_analysis(out, line);
        }
        cbuf_putc(out, '\n');
    }
    if (analysis) {
        digit_buffer buf;
        cbuf_putz(out, "DATA");
        for (size_t i = 0; i < prog->analysis.data.count; ++i) {
            const ast_data_ref* ref = &prog->analysis.data.items[i];
            cbuf_putz(out, i == 0 ? " \"" : ", \"");
            cbuf_putr(out, ref->item->text);
            cbuf_putz(out, "\" in ");
            cbuf_putz(out, uint_to_dec(&buf, ref->line->lineno));
        }
        cbuf_putc(out, '\n');
        const ast_symbol_table* symbols = &prog->analysis.symbols;
        if (symbols->resolved) {
            cbuf_putz(out, "SYMBOLS");
            for (const ast_symbol* symbol = symbols->first; symbol; symbol = symbol->next) {
                cbuf_putz(out, symbol == symbols->first ? " " : ", ");
                dump_symbol(out, symbol);
            }
            cbuf_putc(out, '\n');
        }
    }
}


// Writes 'complex': its primary program first, then the others in the order of
// 'complex->list', each as written by ast_dump_prog()
void ast_dump_complex(char_buffer* out, const ast_complex* complex, bool analysis)
{
    if (complex->primary) {
        ast_dump_prog(out, complex->primary, analysis);
    }
    for (const ast_prog* prog = complex->list; prog; prog = prog->next) {
        if (prog != complex->primary) {
            ast_dump_prog(out, prog, analysis);
        }
    }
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
static void tree_number(tree_dump* t, const ast_known_number* number)
{
    if (!number->got_value) {
        oputz(&t->out, " floating");
    } else {
        oprint(&t->out, " floating=$F", number->value);
    }
    if (number->int_val.good) {
        if (number->int_val.got_value) {
            oprint(&t->out, " integer=$I", number->int_val.value);
        } else {
            oputz(&t->out, " integer=?");
        }
        oputz(&t->out, " range=");
        tree_range(t, number->int_val.min_value, number->int_val.max_value,
                   INT64_MIN, INT64_MAX);
    } else if (number->real.good) {
        oprint(&t->out, " bounds=[$F..$F]", number->real.min_value, number->real.max_value);
    }
}


// Writes what is known about a string
static void tree_string(tree_dump* t, const ast_known_string* string)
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
    oprint(&t->out, "$Z: type=$Z", ast_expr_name(expr->tag), r_name(expr->result));
    switch (expr->tag) {
        case e_lineno:
            if (expr->src.lineno == NO_LINE_NUMBER) {
                oputz(&t->out, " (no line number)");
            } else {
                oprint(&t->out, " $L", expr->src.lineno);
            }
            if (t->analysis && jump) {
                oputz(&t->out, expr->analysis.target ? " (exists)" : " (missing)");
            }
            break;
        case e_varref:
        case e_FN:
            oprint(&t->out, " used_name=$R normalized_name=$R type=$Z",
                   expr->src.varref.used_name->text, expr->src.varref.normalized->text,
                   v_name(expr->src.varref.type));
            if (t->analysis && expr->analysis.symbol) {
                oprint(&t->out, " symbol=#$N", expr->analysis.symbol->index);
            }
            break;
        default:
            if (expr->result == r_number) {
                tree_number(t, &expr->known.number);
            } else if (expr->result == r_string) {
                tree_string(t, &expr->known.string);
            }
            break;
    }
    oputc(&t->out, '\n');
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        tree_expr(t, expr->arguments.items[i], false);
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
static void tree_stmts(tree_dump* t, const ast_stmt_list* list)
{
    for (const ast_stmt* stmt = list->first; stmt; stmt = stmt->next) {
        tree_indent(t);
        oprint(&t->out, "Statement $Z\n", ast_stmt_name(stmt->tag));
        bool jump = stmt->tag != s_LIST;
        for (size_t i = 0; i < stmt->param.count; ++i) {
            tree_expr(t, stmt->param.items[i], jump);
        }
        if (stmt->tag == s_IF) {
            ++t->level;
            tree_indent(t);
            oputz(&t->out, "Body\n");
            ++t->level;
            tree_stmts(t, &stmt->src.body);
            t->level -= 2;
        } else if (stmt->tag == s_DATA) {
            tree_data(t, &stmt->src.data);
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
    tree_stmts(t, &line->stmts);
}


// Writes a program: a heading, its lines, and with analysis its DATA items
// and symbols
static void tree_prog(tree_dump* t, const ast_prog* prog)
{
    oprint(&t->out, "PROGRAM $Z", prog->name ? prog->name->text.str : "(no name)");
    if (prog->open_path) {
        oprint(&t->out, " from $Z", prog->open_path->text.str);
    }
    oputc(&t->out, '\n');
    for (size_t i = 0; i < prog->lines.count; ++i) {
        tree_line(t, prog->lines.items[i]);
    }
    if (t->analysis) {
        oputz(&t->out, "DATA\n");
        for (size_t i = 0; i < prog->analysis.data.count; ++i) {
            const ast_data_ref* ref = &prog->analysis.data.items[i];
            oprint(&t->out, "    '$R' in $L\n", ref->item->text, ref->line->lineno);
        }
        const ast_symbol_table* symbols = &prog->analysis.symbols;
        if (symbols->resolved) {
            oputz(&t->out, "SYMBOLS\n");
        }
        for (const ast_symbol* symbol = symbols->first; symbol; symbol = symbol->next) {
            char_buffer text;
            cbuf_init(&text, 0);
            dump_symbol(&text, symbol);
            oprint(&t->out, "    #$N $R\n", symbol->index, cbuf_getr(&text));
            cbuf_free(&text);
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
void ast_dump_prog_tree(char_buffer* out, const ast_prog* prog, bool analysis)
{
    tree_dump t;
    tree_begin(&t, out, analysis);
    tree_prog(&t, prog);
}


// Write a program complex as a tree: its primary program first, then the
// others in the order of 'complex->list'
void ast_dump_complex_tree(char_buffer* out, const ast_complex* complex, bool analysis)
{
    tree_dump t;
    tree_begin(&t, out, analysis);
    if (complex->primary) {
        tree_prog(&t, complex->primary);
    }
    for (const ast_prog* prog = complex->list; prog; prog = prog->next) {
        if (prog != complex->primary) {
            tree_prog(&t, prog);
        }
    }
}
