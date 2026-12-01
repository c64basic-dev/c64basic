#include <ast/analysis.h>
#include <ast/init.h>
#include <ast/program.h>
#include <ast/types.h>
#include <common.h>
#include <runtime.h>
#include <assert.h>
#include <stddef.h>


// Function called for each statement by visit_statements()
typedef void visit_fn(ast_statement* stmt);


// Call 'visit' for each statement of the list, also those in the body of IF,
// in the order they appear
static void visit_list(const ast_statement_list* list, visit_fn* visit)
{
    for (ast_statement* stmt = list->first; stmt; stmt = stmt->next) {
        visit(stmt);
        if (stmt->tag == s_IF) {
            visit_list(&stmt->u.body, visit);
        }
    }
}


// Call 'visit' for each statement of ast.current, in program order
static void visit_statements(visit_fn* visit)
{
    const ast_program* program = ast.current;
    for (size_t i = 0; i < program->lines.size; ++i) {
        visit_list(&program->lines.array[i]->statements, visit);
    }
}


// Name of the file of ast.current for messages, NULL if none
static const char* program_file(void)
{
    const ast_program* program = ast.current;
    return program->open_path ? program->open_path->text.str : NULL;
}


// Resolve a line number that 'expr' refers to
static void resolve_lineno(ast_expr* expr)
{
    ast_line* target = ast_find_line(expr->u.lineno);
    expr->analysis.target = target;
    if (target) {
        ++target->analysis.references;
    } else {
        location loc = { program_file(), expr->line->lineno };
        msg_begin(msg_class_warning, &loc);
        msg_source(expr->line->source, expr->source_pos);
        msg_print("Line $L does not exist", expr->u.lineno);
        msg_report();
    }
}


// Resolve the line numbers that a statement jumps to. The line numbers of
// LIST are a range, not lines that must exist
static void resolve_statement(ast_statement* stmt)
{
    if (stmt->tag == s_LIST) {
        return;
    }
    for (size_t i = 0; i < stmt->param.count; ++i) {
        ast_expr* expr = stmt->param.elements[i];
        if (expr->tag == e_lineno) {
            resolve_lineno(expr);
        }
    }
}


// Resolve all line numbers in ast.current
void resolve_lines(void)
{
    ast_program* program = ast.current;
    assert(program);
    for (size_t i = 0; i < program->lines.size; ++i) {
        ast_line* line = program->lines.array[i];
        line->analysis.owner = program;
        line->analysis.index = i;
        line->analysis.references = 0;
    }
    visit_statements(resolve_statement);
}


// Add the items of a DATA statement to the list of ast.current
static void collect_statement(ast_statement* stmt)
{
    if (stmt->tag != s_DATA) {
        return;
    }
    ast_program* program = ast.current;
    for (size_t i = 0; i < stmt->u.data.count; ++i) {
        if (program->analysis.data.count == program->analysis.data.cap) {
            size_t cap = program->analysis.data.cap == 0 ? 64 : program->analysis.data.cap * 2;
            program->analysis.data.refs = (ast_data_ref*)xrealloc(program->analysis.data.refs,
                alloc_mul(cap, sizeof(ast_data_ref)));
            program->analysis.data.cap = cap;
        }
        ast_data_ref* ref = &program->analysis.data.refs[program->analysis.data.count++];
        ref->item = &stmt->u.data.items[i];
        ref->line = stmt->line;
    }
}


// Collect the DATA items of ast.current
void collect_data(void)
{
    assert(ast.current);
    ast.current->analysis.data.count = 0;
    visit_statements(collect_statement);
}
