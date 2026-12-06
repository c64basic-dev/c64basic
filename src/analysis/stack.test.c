#include <analysis/cfg.h>
#include <analysis/check.h>
#include <analysis/stack.h>
#include <analysis/symbols.h>
#include <ast.h>
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <testing.h>
#include <stdbool.h>
#include <stdio.h>
#include "test_analysis.h"


// Parse 'source' as ast.current and build its control flow graph, which
// runs analyse_stack()
static void build(const char* source)
{
    if (ast.current) {
        ast_free_prog(ast.current);
    }
    ast.current = ast_new_prog(ustr_get_z("PROG"), ustr_get_z("prog.bas"));
    parse_lines(source, NULL);
    resolve_lines(ast.current);
    collect_data(ast.current);
    resolve_variables(ast.current, false);
    build_cfg(ast.current);
    analysis_check_prog(ast.current);
}


// Statement 'n' of line 'line', counted from 0, in the order of the
// control flow graph, so the body of IF follows IF
static const ast_stmt* stmt_at(size_t line, size_t n)
{
    const ast_cfg* cfg = &ast.current->analysis.cfg;
    for (size_t k = 0; k < cfg->count; ++k) {
        const ast_basic_block* block = cfg->blocks[k];
        for (size_t i = 0; i < block->count; ++i) {
            if (block->stmts[i]->line == ast.current->lines.items[line] && n-- == 0) {
                return block->stmts[i];
            }
        }
    }
    return NULL;
}


// Whether 'stmt' matches exactly 'expect', which is NULL for none, always
// or with 'may_fail', for its variable 'v'
static bool matches(const ast_stmt* stmt, size_t v, const ast_stmt* expect, bool may_fail)
{
    const ast_matches* m = stmt && stmt->analysis.matches ? &stmt->analysis.matches[v] : NULL;
    bool ok = m && m->known && m->may_fail == may_fail && m->count == (expect ? 1u : 0u)
              && (!expect || m->stmts[0] == expect);
    if (!ok) {
        fprintf(stderr, "matches: %s, known %d, may fail %d, count %zu\n", m ? "yes" : "no",
                m ? m->known : 0, m ? m->may_fail : 0, m ? m->count : 0);
    }
    return ok;
}


static bool is_static(const ast_stmt* stmt)
{
    return stmt && stmt->tag == s_FOR && stmt->analysis.static_frame;
}


static bool is_gosub_static(const ast_stmt* stmt)
{
    return stmt && (stmt->tag == s_GOSUB || stmt->tag == s_ON_GOSUB)
           && stmt->analysis.static_frame;
}


// NEXT matches its FOR, which is then static
static void test_loops(void)
{
    build("10 FOR I=1 TO 3:NEXT\n");
    TEST(matches(stmt_at(0, 1), 0, stmt_at(0, 0), false));
    TEST(is_static(stmt_at(0, 0)));
    build("10 FOR I=1 TO 3:FOR J=1 TO 3:NEXT J,I\n");
    TEST(matches(stmt_at(0, 2), 0, stmt_at(0, 1), false));
    TEST(matches(stmt_at(0, 2), 1, stmt_at(0, 0), false));
    TEST(is_static(stmt_at(0, 0)));
    TEST(is_static(stmt_at(0, 1)));
    // NEXT I removes the FOR J above it, which is static too
    build("10 FOR I=1 TO 2:FOR J=1 TO 2:NEXT I\n");
    TEST(matches(stmt_at(0, 2), 0, stmt_at(0, 0), false));
    TEST(is_static(stmt_at(0, 0)));
    // FOR again removes the FOR of its variable
    build("10 FOR I=1 TO 3\n20 IF I=2 THEN 10\n30 NEXT\n");
    TEST(matches(stmt_at(2, 0), 0, stmt_at(0, 0), false));
    TEST(is_static(stmt_at(0, 0)));
}


// Where NEXT may not find its FOR, or find more than one, the FOR keeps its
// frame, and so do all FOR of its variable
static void test_dynamic(void)
{
    build("10 IF A THEN FOR I=1 TO 2\n20 NEXT\n");
    TEST(matches(stmt_at(1, 0), 0, stmt_at(0, 1), true));
    TEST(!is_static(stmt_at(0, 1)));
    build("10 FOR I=1 TO 2:NEXT\n20 IF A THEN FOR I=1 TO 2\n30 NEXT I\n");
    TEST(!is_static(stmt_at(1, 1)));
    TEST(!is_static(stmt_at(0, 0)));
    build("10 IF A THEN FOR I=1 TO 2:GOTO 30\n20 FOR I=3 TO 4\n30 NEXT I\n");
    const ast_matches* m = stmt_at(2, 0)->analysis.matches;
    TEST(m && m->known && m->count == 2 && !m->may_fail);
    TEST(!is_static(stmt_at(0, 1)));
    TEST(!is_static(stmt_at(1, 0)));
}


// RETURN goes back to the GOSUB on the stack; a subroutine that calls
// itself makes the stack unknown
static void test_gosubs(void)
{
    build("10 GOSUB 100:GOSUB 100:END\n100 RETURN\n");
    const ast_matches* m = stmt_at(1, 0)->analysis.matches;
    TEST(m && m->known && m->count == 2 && !m->may_fail);
    build("10 FOR I=1 TO 3:GOSUB 100:NEXT:END\n100 FOR J=1 TO 2:RETURN\n");
    TEST(matches(stmt_at(1, 1), 0, stmt_at(0, 1), false));
    TEST(matches(stmt_at(0, 2), 0, stmt_at(0, 0), false));
    TEST(is_static(stmt_at(0, 0)));
    TEST(is_static(stmt_at(1, 0)));
    build("10 GOSUB 100:END\n100 IF X<50 THEN X=X+1:GOSUB 100\n110 RETURN\n");
    m = stmt_at(2, 0)->analysis.matches;
    TEST(m && !m->known);
    build("10 FOR I=1 TO 2:GOSUB 100:NEXT:END\n100 IF X<50 THEN X=X+1:GOSUB 100\n110 RETURN\n");
    TEST(!is_static(stmt_at(0, 0)));    // The stack is not known everywhere
}


// A GOSUB whose RETURN only goes back to it keeps no frame, unless a FOR
// would see past it
static void test_static_gosubs(void)
{
    build("10 GOSUB 100:END\n100 FOR K=1 TO 3:IF K=2 THEN RETURN\n110 NEXT:RETURN\n");
    TEST(is_gosub_static(stmt_at(0, 0)));
    TEST(is_static(stmt_at(1, 0)));
    build("10 GOSUB 100:GOSUB 100:END\n100 RETURN\n");
    TEST(!is_gosub_static(stmt_at(0, 0)));
    TEST(!is_gosub_static(stmt_at(0, 1)));
    // Without the GOSUB, FOR I in the subroutine would remove the outer one
    build("10 FOR I=1 TO 2:GOSUB 100:NEXT:END\n100 FOR I=7 TO 8:NEXT:RETURN\n");
    TEST(!is_gosub_static(stmt_at(0, 1)));
    build("10 FOR I=1 TO 2:GOSUB 100:NEXT:END\n100 FOR J=7 TO 8:NEXT:RETURN\n");
    TEST(is_gosub_static(stmt_at(0, 1)));
    // ON ... GOSUB keeps its frame
    build("10 ON 1 GOSUB 100:END\n100 RETURN\n");
    TEST(!is_gosub_static(stmt_at(0, 0)));
}


// Tests of stack.c
void test_stack(void)
{
    test_loops();
    test_dynamic();
    test_gosubs();
    test_static_gosubs();
    ast_free_prog(ast.current);
    ast.current = NULL;
}
