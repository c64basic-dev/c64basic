#include <ast/init.h>
#include <ast/stmt.h>
#include <ast/types.h>
#include <runtime.h>
#include <assert.h>
#include <string.h>


// Create a statement in the line being built
ast_stmt* ast_new_stmt(stmt_tag tag)
{
    assert(ast.build.line);
    ast_stmt* stmt = region_object(ast.build.region, ast_stmt);
    stmt->tag = tag;
    stmt->line = ast.build.line;
    return stmt;
}


// Append 'stmt', if not NULL, to 'list'
void ast_add_stmt(ast_stmt_list* list, ast_stmt* stmt)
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


// Append an item, all zero, to 'list', which grows in the line being built
ast_data_item* ast_add_data_item(ast_data_list* list)
{
    if (list->count == list->cap) {
        size_t cap = list->cap == 0 ? 32 : list->cap * 2;
        assert(ast.build.line);
        ast_data_item* items = region_array(ast.build.region, ast_data_item, cap);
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
