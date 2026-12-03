#ifndef TEST_AST_H
#define TEST_AST_H

#include <ast/types.h>
#include <stddef.h>


// Tests of the ast library, one per source file
void test_resolve(void);
void test_check(void);
void test_debug(void);
void test_info(void);
void test_init(void);
void test_prog(void);


// Building trees by hand for the tests, see build.test.c. All but
// build_line() create nodes in the line being built
ast_line* build_line(line_number lineno, const char* source);
ast_expr* build_num(integer value, size_t pos);
ast_expr* build_str(const char* text, size_t pos);
ast_expr* build_var(const char* name, varref_type type, size_t pos);
ast_expr* build_lineno(line_number lineno, size_t pos);
ast_expr* build_node(expr_tag tag, result_type result, size_t pos, ast_expr* first,
                     ast_expr* second);
ast_stmt* build_stmt(ast_stmt_list* list, stmt_tag tag, size_t pos,
                     ast_expr* first, ast_expr* second, ast_expr* third);
ast_stmt* build_data(ast_stmt_list* list, size_t pos, const char* text);


#endif // TEST_AST_H
