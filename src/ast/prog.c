#include <ast/init.h>
#include <ast/line.h>
#include <ast/prog.h>
#include <ast/types.h>
#include <common.h>
#include <runtime.h>
#include <assert.h>
#include <stdbool.h>
#include <string.h>


// Create an empty program
ast_prog* ast_new_prog(ustring name, ustring open_path)
{
    ast_prog* prog = xcalloc_object(ast_prog);
    prog->name = name;
    prog->open_path = open_path;
    return prog;
}


// Free a program and its lines
void ast_free_prog(ast_prog* prog)
{
    if (prog) {
        for (size_t i = 0; i < prog->lines.count; ++i) {
            ast_free_line(prog->lines.items[i]);
        }
        xfree(prog->lines.items);
        xfree(prog->analysis.data.items);
        symtab_free(&prog->analysis.symbols.table);
        region_free_all(&prog->analysis.symbols.region);
        region_free_all(&prog->analysis.cfg.region);
        xfree(prog);
    }
}


// Index of the first line in 'prog' with a line number at least 'lineno',
// or the number of lines if there is none
static size_t lower_bound(const ast_prog* prog, line_number lineno)
{
    size_t low = 0;
    size_t high = prog->lines.count;
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        if (prog->lines.items[mid]->lineno < lineno) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }
    return low;
}


// Make room for one more line
static void grow(ast_prog* prog)
{
    if (prog->lines.count == prog->lines.cap) {
        size_t cap = prog->lines.cap == 0 ? 64 : prog->lines.cap * 2;
        prog->lines.items = (ast_line**)xrealloc(prog->lines.items,
            alloc_mul(cap, sizeof(ast_line*)));
        prog->lines.cap = cap;
    }
}


// Insert, replace or delete a line in ast.current
void ast_prog_modify(ast_line* line)
{
    ast_prog* prog = ast.current;
    assert(prog);
    assert(line->lineno != NO_LINE_NUMBER);
    size_t index = lower_bound(prog, line->lineno);
    ast_line** array = prog->lines.items;
    bool found = index < prog->lines.count && array[index]->lineno == line->lineno;
    bool empty = line->stmts.count == 0;

    if (found) {
        ast_free_line(array[index]);
        if (empty) {
            memmove(&array[index], &array[index + 1],
                (prog->lines.count - index - 1) * sizeof(ast_line*));
            --prog->lines.count;
        } else {
            array[index] = line;
        }
    } else if (!empty) {
        grow(prog);
        array = prog->lines.items;
        memmove(&array[index + 1], &array[index],
            (prog->lines.count - index) * sizeof(ast_line*));
        array[index] = line;
        ++prog->lines.count;
    }
    if (empty) {
        ast_free_line(line);
    }
}


// Add a line at the end of ast.current
void ast_prog_append(ast_line* line)
{
    ast_prog* prog = ast.current;
    assert(prog);
    const char* file = prog->open_path ? prog->open_path->text.str : NULL;
    size_t size = prog->lines.count;
    line_number last = size > 0 ? prog->lines.items[size - 1]->lineno : 0;
    if (line->lineno == NO_LINE_NUMBER) {
        msg_begin(msg_class_error, NULL);
        msg_prog_line(line->source, 0);
        msg_print("Line number missing in $Z", file ? file : "the program");
        if (size > 0) {
            msg_print(", after line $L", last);
        }
        ast_free_line(line);
        msg_report();
        die();
    }
    if (line->stmts.count == 0) {
        location loc = { file, line->lineno };
        msg_begin(msg_class_error, &loc);
        msg_prog_line(line->source, 0);
        msg_print("Line $L has no statements", line->lineno);
        ast_free_line(line);
        msg_report();
        die();
    }
    if (size > 0 && line->lineno <= last) {
        location loc = { file, line->lineno };
        msg_begin(msg_class_error, &loc);
        msg_prog_line(line->source, 0);
        if (line->lineno == last) {
            msg_print("Line $L appears twice", last);
        } else {
            msg_print("Line $L comes after line $L; line numbers must increase",
                line->lineno, last);
        }
        ast_free_line(line);
        msg_report();
        die();
    }
    grow(prog);
    prog->lines.items[prog->lines.count++] = line;
}


// Find a line in 'prog'
ast_line* ast_find_line(const ast_prog* prog, line_number lineno)
{
    size_t index = lower_bound(prog, lineno);
    if (index < prog->lines.count && prog->lines.items[index]->lineno == lineno) {
        return prog->lines.items[index];
    }
    return NULL;
}


// Call 'visit' for each statement of the list, also those in the body of IF,
// in the order they appear
static void visit_list(const ast_stmt_list* list, ast_visit_stmt_fn* visit, void* user)
{
    for (ast_stmt* stmt = list->first; stmt; stmt = stmt->next) {
        visit(user, stmt);
        if (stmt->tag == s_IF) {
            visit_list(&stmt->src.body, visit, user);
        }
    }
}


// Call 'visit' for each statement of 'prog', in program order
void ast_visit_stmts(const ast_prog* prog, ast_visit_stmt_fn* visit, void* user)
{
    for (size_t i = 0; i < prog->lines.count; ++i) {
        visit_list(&prog->lines.items[i]->stmts, visit, user);
    }
}


// Visit 'expr' and its sub-expressions, depth first
void ast_visit_expr(ast_expr* expr, ast_visit_expr_fn* pre, ast_visit_expr_fn* post,
                    void* user)
{
    if (pre) {
        pre(user, expr);
    }
    for (size_t i = 0; i < expr->arguments.count; ++i) {
        ast_visit_expr(expr->arguments.items[i], pre, post, user);
    }
    if (post) {
        post(user, expr);
    }
}


// Name of the file of 'prog' for messages, NULL if none
const char* ast_prog_file(const ast_prog* prog)
{
    return prog->open_path ? prog->open_path->text.str : NULL;
}
