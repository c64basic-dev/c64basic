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
        for (size_t i = 0; i < prog->lines.size; ++i) {
            ast_free_line(prog->lines.array[i]);
        }
        xfree(prog->lines.array);
        xfree(prog->analysis.data.refs);
        symtab_free(&prog->analysis.symbols.table);
        region_free_all(&prog->analysis.symbols.region);
        xfree(prog);
    }
}


// Index of the first line in 'prog' with a line number at least 'lineno',
// or the number of lines if there is none
static size_t lower_bound(const ast_prog* prog, line_number lineno)
{
    size_t low = 0;
    size_t high = prog->lines.size;
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        if (prog->lines.array[mid]->lineno < lineno) {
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
    if (prog->lines.size == prog->lines.cap) {
        size_t cap = prog->lines.cap == 0 ? 64 : prog->lines.cap * 2;
        prog->lines.array = (ast_line**)xrealloc(prog->lines.array,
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
    ast_line** array = prog->lines.array;
    bool found = index < prog->lines.size && array[index]->lineno == line->lineno;
    bool empty = line->stmts.count == 0;

    if (found) {
        ast_free_line(array[index]);
        if (empty) {
            memmove(&array[index], &array[index + 1],
                (prog->lines.size - index - 1) * sizeof(ast_line*));
            --prog->lines.size;
        } else {
            array[index] = line;
        }
    } else if (!empty) {
        grow(prog);
        array = prog->lines.array;
        memmove(&array[index + 1], &array[index],
            (prog->lines.size - index) * sizeof(ast_line*));
        array[index] = line;
        ++prog->lines.size;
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
    size_t size = prog->lines.size;
    line_number last = size > 0 ? prog->lines.array[size - 1]->lineno : 0;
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
    prog->lines.array[prog->lines.size++] = line;
}


// Find a line in ast.current
ast_line* ast_find_line(line_number lineno)
{
    const ast_prog* prog = ast.current;
    assert(prog);
    size_t index = lower_bound(prog, lineno);
    if (index < prog->lines.size && prog->lines.array[index]->lineno == lineno) {
        return prog->lines.array[index];
    }
    return NULL;
}


// Call 'visit' for each statement of the list, also those in the body of IF,
// in the order they appear
static void visit_list(const ast_stmt_list* list, ast_visit_fn* visit)
{
    for (ast_stmt* stmt = list->first; stmt; stmt = stmt->next) {
        visit(stmt);
        if (stmt->tag == s_IF) {
            visit_list(&stmt->src.body, visit);
        }
    }
}


// Call 'visit' for each statement of ast.current, in program order
void ast_visit_stmts(ast_visit_fn* visit)
{
    const ast_prog* prog = ast.current;
    for (size_t i = 0; i < prog->lines.size; ++i) {
        visit_list(&prog->lines.array[i]->stmts, visit);
    }
}


// Name of the file of ast.current for messages, NULL if none
const char* ast_prog_file(void)
{
    const ast_prog* prog = ast.current;
    return prog->open_path ? prog->open_path->text.str : NULL;
}
