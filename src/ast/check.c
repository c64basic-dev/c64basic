#include <ast/check.h>
#include <ast/debug.h>
#include <ast/expr.h>
#include <ast/info.h>
#include <ast/init.h>
#include <ast/types.h>
#include <common.h>
#include <runtime.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>


// What is being checked
typedef struct {
    const ast_prog*     prog;       // NULL when a line is checked alone
    const ast_line*     line;
    bool                analysis;   // Check the results of analysis too
    size_t*             counts;     // Counted for each line of 'prog', in
                                    // ast.check, so it is not lost if the
                                    // check stops with longjmp()
    size_t              data_index; // Next DATA item in prog->analysis.data
} checker;


// Report a bad tree at 'pos' in the line being checked, if any, and stop
NORETURN static void bad(const checker* c, size_t pos, const char* format, ...)
{
    const ast_line* line = c->line;
    const char* file = NULL;
    if (c->prog && c->prog->open_path) {
        file = c->prog->open_path->text.str;
    }
    location loc = { file, line ? line->lineno : NO_LINE_NUMBER };
    msg_begin(msg_class_error, loc.line != NO_LINE_NUMBER ? &loc : NULL);
    if (line) {
        size_t len = strlen(line->source);
        // A line of a program is usually not on the screen
        if (c->prog) {
            msg_prog_line(line->source, pos <= len ? pos : len);
        } else {
            msg_source(line->source, pos <= len ? pos : len);
        }
    }
    msg_print("Bad syntax tree: ");
    va_list va;
    va_start(va, format);
    msg_vprint(format, va);
    va_end(va);
    msg_report();
    die();
}


// Number of code points in 'text', which is valid UTF-8
static size_t count_codes(char_range text)
{
    size_t count = 0;
    for (size_t i = 0; i < text.len; ++i) {
        if (((unsigned char)text.str[i] & 0xC0) != 0x80) {
            ++count;
        }
    }
    return count;
}


// The type of the value of a variable of type 'type'
static result_type varref_result(varref_type type)
{
    return (type == v_string || type == v_string_array) ? r_string : r_number;
}


// Whether 'expr' is what 'letter' stands for, see <ast/info.h>. 'before' is
// the element before it, NULL if none
static bool is_kind(char letter, const ast_expr* expr, const ast_expr* before)
{
    bool has_value = expr->result == r_number || expr->result == r_string;
    switch (letter) {
        case 'N': return expr->result == r_number;
        case 'S': return expr->result == r_string;
        case '?': return has_value;
        case '=': return has_value && before && expr->result == before->result;
        case 'Q': return expr->tag == e_string;
        case 'L': return expr->tag == e_lineno;
        case 'V': return expr->tag == e_varref || expr->tag == e_TI_dollar;
        case 'F': return expr->tag == e_varref && expr->src.varref.type == v_float;
        case 'C': return expr->tag == e_varref && (expr->src.varref.type == v_float
                                                   || expr->src.varref.type == v_integer);
        case 'P': return has_value || expr->tag == e_semicolon || expr->tag == e_comma
                      || expr->tag == e_TAB || expr->tag == e_SPC;
        case 'D': return expr->tag == e_FN && expr->arguments.count == 1
                      && is_kind('F', expr->arguments.items[0], NULL);
        default : return false;
    }
}


// What 'letter' stands for, for messages
static const char* kind_name(char letter)
{
    switch (letter) {
        case 'N': return "a number";
        case 'S': return "a string";
        case '?': return "a number or a string";
        case '=': return "of the same type as the one before";
        case 'Q': return "a string literal";
        case 'L': return "a line number";
        case 'V': return "a variable";
        case 'F': return "a simple floating point variable";
        case 'C': return "a simple numeric variable";
        case 'P': return "an item of PRINT";
        case 'D': return "FN with a simple floating point variable as parameter";
        default : return "(bad description)";
    }
}


// How an array matches one alternative of a description
typedef struct {
    bool    ok;
    size_t  index;      // Where it stopped matching
    char    letter;     // What was expected there, '\0' if nothing more
} match;


// Match 'array' against the description from 'begin' to 'end'
static match match_alternative(const char* begin, const char* end, const ast_expr_array* array)
{
    match m = { false, 0, '\0' };
    bool optional = false;
    for (const char* p = begin; p < end; ++p) {
        char letter = *p;
        if (letter == '|') {
            optional = true;
            continue;
        }
        const ast_expr* before = m.index > 0 ? array->items[m.index - 1] : NULL;
        if (p + 1 < end && p[1] == '*') {
            ++p;
            while (m.index < array->count
                   && is_kind(letter, array->items[m.index], before)) {
                before = array->items[m.index++];
            }
            continue;
        }
        if (m.index == array->count) {
            m.ok = optional;
            m.letter = letter;
            return m;
        }
        if (!is_kind(letter, array->items[m.index], before)) {
            m.letter = letter;
            return m;
        }
        ++m.index;
    }
    m.ok = m.index == array->count;
    return m;
}


static void check_expr(checker* c, const ast_expr* expr);


// Check that 'array', the parameters or arguments ('what') of the node
// 'owner' at 'pos', matches 'description', and check its elements
static void check_array(checker* c, const char* what, const char* owner, size_t pos,
                        const char* description, const ast_expr_array* array)
{
    if (array->count > array->cap || (array->count > 0 && !array->items)) {
        bad(c, pos, "the $Zs of $Z are not a valid array", what, owner);
    }
    for (size_t i = 0; i < array->count; ++i) {
        if (!array->items[i]) {
            bad(c, pos, "$Z $N of $Z is missing", what, i + 1, owner);
        }
    }

    // Of the alternatives that do not match, the one that went furthest
    match best = { false, 0, '\0' };
    bool first = true;
    const char* begin = description;
    for (;;) {
        const char* end = strchr(begin, '/');
        if (!end) {
            end = begin + strlen(begin);
        }
        match m = match_alternative(begin, end, array);
        if (m.ok) {
            best = m;
            break;
        }
        if (first || m.index > best.index) {
            best = m;
        }
        first = false;
        if (*end == '\0') {
            break;
        }
        begin = end + 1;
    }
    if (!best.ok) {
        if (best.index == array->count) {
            bad(c, pos, "$Z has $N $Zs, but needs one more, $Z", owner, array->count,
                what, kind_name(best.letter));
        }
        const ast_expr* expr = array->items[best.index];
        if (best.letter == '\0') {
            bad(c, expr->source_pos, "$Z $N of $Z is one too many: $Z",
                what, best.index + 1, owner, ast_expr_name(expr->tag));
        }
        bad(c, expr->source_pos, "$Z $N of $Z must be $Z, not $Z",
            what, best.index + 1, owner, kind_name(best.letter), ast_expr_name(expr->tag));
    }

    for (size_t i = 0; i < array->count; ++i) {
        check_expr(c, array->items[i]);
    }
}


// Check what is known about a number at 'pos'
static void check_known_number(checker* c, size_t pos, const ast_known_number* number)
{
    const ast_known_int* int_val = &number->int_val;
    if (number->real.good && !(number->real.min_value <= number->real.max_value)) {
        bad(c, pos, "the bounds $F to $F are empty", number->real.min_value,
            number->real.max_value);
    }
    if (!int_val->good) {
        return;
    }
    if (int_val->min_value > int_val->max_value) {
        bad(c, pos, "the integer range $I to $I is empty", int_val->min_value, int_val->max_value);
    }
    if (int_val->got_value) {
        if (int_val->value != int_val->min_value || int_val->value != int_val->max_value) {
            bad(c, pos, "the integer value $I is not the whole range $I to $I",
                int_val->value, int_val->min_value, int_val->max_value);
        }
        if (number->got_value && number->value != (floating)int_val->value) {
            bad(c, pos, "the value $F is not the integer value $I", number->value, int_val->value);
        }
    }
}


// Check what is known about a string at 'pos'
static void check_known_string(checker* c, size_t pos, const ast_known_string* string)
{
    if (string->min_units > string->max_units || string->min_codes > string->max_codes) {
        bad(c, pos, "the range of the length of a string is empty");
    }
    if (string->got_value) {
        size_t units = string->value.len;
        size_t codes = count_codes(string->value);
        if (units != string->min_units || units != string->max_units
            || codes != string->min_codes || codes != string->max_codes) {
            bad(c, pos, "the length of a string is not that of its value");
        }
    }
}


// Check the name and type of a variable in 'expr', which is 'what'
static void check_varref(checker* c, const ast_expr* expr, const char* what)
{
    const ast_varref* varref = &expr->src.varref;
    if (!varref->used_name || !varref->normalized) {
        bad(c, expr->source_pos, "$Z has no name", what);
    }
    if (varref->type <= v_undefined || varref->type >= v_end_of_values) {
        bad(c, expr->source_pos, "$Z has the bad type $I", what, (integer)varref->type);
    }
    if (varref->key != ast_varref_key(varref)) {
        bad(c, expr->source_pos, "$Z does not have the key of its name and type", what);
    }
}


// Check the type of the value of 'expr', as 'info' describes it
static void check_result(checker* c, const ast_expr* expr, const ast_expr_info* info)
{
    result_type expected = r_undefined;
    switch (info->result) {
        case 'N': expected = r_number; break;
        case 'S': expected = r_string; break;
        case 'L': expected = r_lineno; break;
        case '-': expected = r_undefined; break;
        case '*':
            if (expr->tag == e_varref) {
                expected = varref_result(expr->src.varref.type);
            } else {
                expected = expr->arguments.items[0]->result;
            }
            break;
        default:
            bad(c, expr->source_pos, "bad description of $Z", info->name);
    }
    if (expr->result != expected) {
        bad(c, expr->source_pos, "$Z has the type $Z, not $Z",
            info->name, r_name(expr->result), r_name(expected));
    }
}


// Check an expression and its sub-expressions
static void check_expr(checker* c, const ast_expr* expr)
{
    const ast_expr_info* info = ast_expr_info_of(expr->tag);
    if (!info) {
        bad(c, expr->source_pos, "an expression has the bad tag $I", (integer)expr->tag);
    }
    if (expr->line != c->line) {
        bad(c, expr->source_pos, "$Z belongs to another line", info->name);
    }
    if (expr->source_pos > strlen(c->line->source)) {
        bad(c, 0, "$Z is at $N, after the end of the line", info->name, expr->source_pos);
    }
    if (expr->tag != e_lineno && expr->analysis.target) {
        bad(c, expr->source_pos, "$Z has a target line", info->name);
    }
    if (expr->tag != e_varref && expr->tag != e_FN && expr->analysis.symbol) {
        bad(c, expr->source_pos, "$Z has a symbol", info->name);
    }

    switch (expr->tag) {
        case e_varref:
            check_varref(c, expr, "a variable");
            if (expr->src.varref.type == v_FN) {
                bad(c, expr->source_pos, "a variable has the type of FN");
            }
            if (ast_is_array(expr->src.varref.type) != (expr->arguments.count > 0)) {
                bad(c, expr->source_pos, ast_is_array(expr->src.varref.type)
                    ? "an array has no indices" : "a simple variable has indices");
            }
            break;
        case e_FN:
            check_varref(c, expr, "FN");
            if (expr->src.varref.type != v_FN) {
                bad(c, expr->source_pos, "FN does not have the type of FN");
            }
            break;
        case e_lineno:
            if (expr->src.lineno == NO_LINE_NUMBER) {
                bad(c, expr->source_pos, "a line number is missing");
            }
            break;
        case e_number:
        case e_string:
            if ((expr->tag == e_number && !expr->known.number.got_value)
                || (expr->tag == e_string && !expr->known.string.got_value)) {
                bad(c, expr->source_pos, "a literal $Z has no value", info->name);
            }
            break;
        default:
            break;
    }

    check_array(c, "argument", info->name, expr->source_pos, info->arguments, &expr->arguments);
    check_result(c, expr, info);
    if (expr->result == r_number) {
        check_known_number(c, expr->source_pos, &expr->known.number);
    } else if (expr->result == r_string) {
        check_known_string(c, expr->source_pos, &expr->known.string);
    }
}


static void check_list(checker* c, const ast_stmt_list* list);


// Check the items of DATA in 'stmt'
static void check_data(checker* c, const ast_stmt* stmt)
{
    const ast_data_list* list = &stmt->src.data;
    if (list->count > list->cap || (list->count > 0 && !list->items)) {
        bad(c, stmt->source_pos, "the items of DATA are not a valid array");
    }
    for (size_t i = 0; i < list->count; ++i) {
        const ast_data_item* item = &list->items[i];
        if (item->codes != count_codes(item->text)) {
            bad(c, stmt->source_pos, "item $N of DATA has $N code points, not $N",
                i + 1, count_codes(item->text), item->codes);
        }
        if (item->is_number) {
            if (!item->number.got_value) {
                bad(c, stmt->source_pos, "item $N of DATA is a number without value", i + 1);
            }
            check_known_number(c, stmt->source_pos, &item->number);
        }
    }
}


// Check a statement and its parameters, and the body of IF
static void check_stmt(checker* c, const ast_stmt* stmt)
{
    const ast_stmt_info* info = ast_stmt_info_of(stmt->tag);
    if (!info) {
        bad(c, stmt->source_pos, "a statement has the bad tag $I", (integer)stmt->tag);
    }
    if (stmt->line != c->line) {
        bad(c, stmt->source_pos, "$Z belongs to another line", info->name);
    }
    if (stmt->source_pos > strlen(c->line->source)) {
        bad(c, 0, "$Z is at $N, after the end of the line", info->name, stmt->source_pos);
    }
    check_array(c, "parameter", info->name, stmt->source_pos, info->param, &stmt->param);
    if (stmt->tag == s_IF) {
        check_list(c, &stmt->src.body);
    } else if (stmt->tag == s_DATA) {
        check_data(c, stmt);
    }
}


// Check a list of statements and the statements in it
static void check_list(checker* c, const ast_stmt_list* list)
{
    size_t count = 0;
    const ast_stmt* last = NULL;
    for (const ast_stmt* stmt = list->first; stmt; stmt = stmt->next) {
        check_stmt(c, stmt);
        last = stmt;
        if (++count > list->count) {
            break;
        }
    }
    if (count != list->count || last != list->last) {
        bad(c, 0, "a list of statements says it has $N, but has $N", list->count, count);
    }
}


// Check one line
void ast_check_line(const ast_line* line)
{
    checker c = { NULL, line, false, NULL, 0 };
    check_list(&c, &line->stmts);
}


// The index of the line in 'prog' with the line number, or the number of
// lines if there is none
static size_t find_line(const ast_prog* prog, line_number lineno)
{
    size_t low = 0;
    size_t high = prog->lines.count;
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        line_number here = prog->lines.items[mid]->lineno;
        if (here == lineno) {
            return mid;
        }
        if (here < lineno) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }
    return prog->lines.count;
}


// Check what resolve_lines() and collect_data() found in a list of
// statements, and count the jumps to each line
static void check_list_analysis(checker* c, const ast_stmt_list* list)
{
    const ast_prog* prog = c->prog;
    const ast_data_ref_array* data = &prog->analysis.data;
    for (const ast_stmt* stmt = list->first; stmt; stmt = stmt->next) {
        for (size_t i = 0; i < stmt->param.count; ++i) {
            const ast_expr* expr = stmt->param.items[i];
            if (expr->tag != e_lineno) {
                continue;
            }
            if (stmt->tag == s_LIST) {
                if (expr->analysis.target) {
                    bad(c, expr->source_pos, "a line number of LIST has a target line");
                }
                continue;
            }
            size_t index = find_line(prog, expr->src.lineno);
            const ast_line* target = index < prog->lines.count ? prog->lines.items[index] : NULL;
            if (expr->analysis.target != target) {
                bad(c, expr->source_pos, "the target of line number $L is wrong", expr->src.lineno);
            }
            if (target) {
                ++c->counts[index];
            }
        }
        if (stmt->tag == s_IF) {
            check_list_analysis(c, &stmt->src.body);
        } else if (stmt->tag == s_DATA) {
            for (size_t i = 0; i < stmt->src.data.count; ++i, ++c->data_index) {
                if (c->data_index >= data->count
                    || data->items[c->data_index].item != &stmt->src.data.items[i]
                    || data->items[c->data_index].line != c->line) {
                    bad(c, stmt->source_pos, "item $N of DATA is not number $N of the program",
                        i + 1, c->data_index + 1);
                }
            }
        }
    }
}


// A zeroed array of 'size' counts, kept in ast.check
static size_t* zeroed_counts(size_t size)
{
    if (ast.check.cap < size) {
        xfree(ast.check.counts);
        ast.check.counts = xcalloc_array(size_t, size);
        ast.check.cap = size;
    }
    if (size > 0) {
        memset(ast.check.counts, 0, size * sizeof(size_t));
    }
    return ast.check.counts;
}


// Check what resolve_lines() and collect_data() found in c->program
static void check_lines_and_data(checker* c)
{
    const ast_prog* prog = c->prog;
    c->counts = zeroed_counts(prog->lines.count);
    c->data_index = 0;
    for (size_t i = 0; i < prog->lines.count; ++i) {
        c->line = prog->lines.items[i];
        if (c->line->analysis.owner != prog || c->line->analysis.index != i) {
            bad(c, 0, "the line does not know its place in the program");
        }
        check_list_analysis(c, &c->line->stmts);
    }
    for (size_t i = 0; i < prog->lines.count; ++i) {
        c->line = prog->lines.items[i];
        if (c->line->analysis.references != c->counts[i]) {
            bad(c, 0, "the line is jumped to $N times, but says $N",
                c->counts[i], c->line->analysis.references);
        }
    }
    if (c->data_index != prog->analysis.data.count) {
        c->line = prog->analysis.data.items[c->data_index].line;
        bad(c, 0, "the program has $N DATA items, not $N",
            c->data_index, prog->analysis.data.count);
    }
}


// Check the results of analysis of c->program
static void check_analysis(checker* c)
{
    check_lines_and_data(c);
    c->counts = NULL;
}


// Check all lines of 'prog', and the results of analysis if 'analysis'
void ast_check_prog(const ast_prog* prog, bool analysis)
{
    checker c = { prog, NULL, analysis, NULL, 0 };
    const ast_line_array* lines = &prog->lines;
    for (size_t i = 0; i < lines->count; ++i) {
        c.line = lines->items[i];
        if (c.line->lineno == NO_LINE_NUMBER) {
            bad(&c, 0, "a line of the program has no line number");
        }
        if (i > 0 && c.line->lineno <= lines->items[i - 1]->lineno) {
            bad(&c, 0, "line $L comes after line $L", c.line->lineno,
                lines->items[i - 1]->lineno);
        }
        if (c.line->stmts.count == 0) {
            bad(&c, 0, "a line of the program has no statements");
        }
        check_list(&c, &c.line->stmts);
    }
    if (analysis) {
        check_analysis(&c);
    }
}
