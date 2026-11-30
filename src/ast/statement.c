#include <common.h>
#include <runtime.h>
#include <ast/statement.h>
#include <ast/types.h>
#include <ast/init.h>
#include <string.h>


// Allocates a statement with the given tag
ast_statement* ast_new_statement(statement_tag tag)
{
    ast_statement* stmt = region_object(ast.region, ast_statement);
    stmt->tag = tag;
    stmt->line = ast.line;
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


// Appends an item, all zero, to 'list' and returns it
ast_data_item* ast_add_data_item(ast_data_list* list)
{
    if (list->count == list->cap) {
        size_t cap = list->cap == 0 ? 32 : list->cap * 2;
        ast_data_item* items = region_array(ast.region, ast_data_item, cap);
        if (list->count > 0) {
            memcpy(items, list->items, list->count * sizeof(ast_data_item));
        }
        list->items = items;
        list->cap = cap;
    }
    ast_data_item* item = &list->items[list->count++];
    memset(item, 0, sizeof(*item));
    return item;
}
