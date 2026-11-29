#include <common.h>
#include <runtime.h>
#include <ast/statement.h>
#include <ast/types.h>
#include <ast/init.h>


// Allocates a statement with the given tag
ast_statement* ast_new_statement(statement_tag tag)
{
    ast_statement* stmt = region_object(ast.region, ast_statement);
    stmt->tag = tag;
    return stmt;
}


// Append statement to list
void ast_add_statement(ast_statement_list* list, ast_statement* stmt)
{
    if (stmt) {
        if (list->first) {
            list->last->next = stmt;
        } else {
            list->first = stmt;
        }
        list->last = stmt;
        ++list->count;
    }
}
