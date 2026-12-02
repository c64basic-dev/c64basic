#include <ast/init.h>
#include <ast/line.h>
#include <ast/program.h>
#include <ast/types.h>
#include <common.h>
#include <runtime.h>
#include <assert.h>
#include <stdbool.h>
#include <string.h>


// Create an empty program
ast_program* ast_new_program(ustring name, ustring open_path)
{
    ast_program* program = xcalloc_object(ast_program);
    program->name = name;
    program->open_path = open_path;
    return program;
}


// Free a program and its lines
void ast_free_program(ast_program* program)
{
    if (program) {
        for (size_t i = 0; i < program->lines.size; ++i) {
            ast_free_line(program->lines.array[i]);
        }
        xfree(program->lines.array);
        xfree(program->analysis.data.refs);
        xfree(program);
    }
}


// Index of the first line in 'program' with a line number at least 'lineno',
// or the number of lines if there is none
static size_t lower_bound(const ast_program* program, line_number lineno)
{
    size_t low = 0;
    size_t high = program->lines.size;
    while (low < high) {
        size_t mid = low + (high - low) / 2;
        if (program->lines.array[mid]->lineno < lineno) {
            low = mid + 1;
        } else {
            high = mid;
        }
    }
    return low;
}


// Make room for one more line
static void grow(ast_program* program)
{
    if (program->lines.size == program->lines.cap) {
        size_t cap = program->lines.cap == 0 ? 64 : program->lines.cap * 2;
        program->lines.array = (ast_line**)xrealloc(program->lines.array,
            alloc_mul(cap, sizeof(ast_line*)));
        program->lines.cap = cap;
    }
}


// Insert, replace or delete a line in ast.current
void ast_program_modify(ast_line* line)
{
    ast_program* program = ast.current;
    assert(program);
    assert(line->lineno != NO_LINE_NUMBER);
    size_t index = lower_bound(program, line->lineno);
    ast_line** array = program->lines.array;
    bool found = index < program->lines.size && array[index]->lineno == line->lineno;
    bool empty = line->statements.count == 0;

    if (found) {
        ast_free_line(array[index]);
        if (empty) {
            memmove(&array[index], &array[index + 1],
                (program->lines.size - index - 1) * sizeof(ast_line*));
            --program->lines.size;
        } else {
            array[index] = line;
        }
    } else if (!empty) {
        grow(program);
        array = program->lines.array;
        memmove(&array[index + 1], &array[index],
            (program->lines.size - index) * sizeof(ast_line*));
        array[index] = line;
        ++program->lines.size;
    }
    if (empty) {
        ast_free_line(line);
    }
}


// Add a line at the end of ast.current
void ast_program_append(ast_line* line)
{
    ast_program* program = ast.current;
    assert(program);
    const char* file = program->open_path ? program->open_path->text.str : NULL;
    size_t size = program->lines.size;
    line_number last = size > 0 ? program->lines.array[size - 1]->lineno : 0;
    if (line->lineno == NO_LINE_NUMBER) {
        msg_begin(msg_class_error, NULL);
        msg_source(line->source, 0);
        msg_print("Line number missing in $Z", file ? file : "the program");
        if (size > 0) {
            msg_print(", after line $L", last);
        }
        ast_free_line(line);
        msg_report();
        die();
    }
    if (line->statements.count == 0) {
        location loc = { file, line->lineno };
        msg_begin(msg_class_error, &loc);
        msg_source(line->source, 0);
        msg_print("Line $L has no statements", line->lineno);
        ast_free_line(line);
        msg_report();
        die();
    }
    if (size > 0 && line->lineno <= last) {
        location loc = { file, line->lineno };
        msg_begin(msg_class_error, &loc);
        msg_source(line->source, 0);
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
    grow(program);
    program->lines.array[program->lines.size++] = line;
}


// Find a line in ast.current
ast_line* ast_find_line(line_number lineno)
{
    const ast_program* program = ast.current;
    assert(program);
    size_t index = lower_bound(program, lineno);
    if (index < program->lines.size && program->lines.array[index]->lineno == lineno) {
        return program->lines.array[index];
    }
    return NULL;
}
