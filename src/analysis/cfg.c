#include <analysis/cfg.h>
#include <analysis/stack.h>
#include <ast.h>
#include <common.h>
#include <runtime.h>
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>


// The index of a statement that does not exist
#define NO_STMT SIZE_MAX


// A statement in program order, as build_cfg() finds it
typedef struct {
    ast_stmt*   stmt;
    size_t      after;      // Index of the first statement after it, and
                            // after the body if it is IF; NO_STMT if none
    size_t      first_edge; // Its edges are in builder.edges from here
    size_t      edge_count;
    bool        leader;     // A basic block begins with it
} stmt_entry;


// An edge as build_cfg() finds it, before there are blocks: to the
// statement with the index 'target', or NO_STMT for none
typedef struct {
    edge_kind   kind;
    size_t      target;
} stmt_edge;


// What build_cfg() works on. The arrays are temporary
typedef struct {
    ast_prog*   prog;
    stmt_entry* stmts;      // All statements, in program order
    size_t      count;
    size_t      cap;
    size_t*     line_first; // Index of the first statement of each line
    stmt_edge*  edges;      // The edges of all statements, in their order
    size_t      edge_count;
    size_t      edge_cap;
} builder;


// Add the statements of 'list' and the bodies of IF in it to the
// statements of 'b', in program order
static void add_stmts(builder* b, const ast_stmt_list* list)
{
    for (ast_stmt* stmt = list->first; stmt; stmt = stmt->next) {
        if (b->count == b->cap) {
            b->cap = b->cap == 0 ? 256 : b->cap * 2;
            b->stmts = (stmt_entry*)xrealloc(b->stmts, alloc_mul(b->cap, sizeof(stmt_entry)));
        }
        size_t index = b->count++;
        stmt_entry* entry = &b->stmts[index];
        entry->stmt = stmt;
        entry->first_edge = 0;
        entry->edge_count = 0;
        entry->leader = false;
        if (stmt->tag == s_IF) {
            add_stmts(b, &stmt->src.body);
        }
        // b->stmts may have moved
        b->stmts[index].after = b->count;
    }
}


// Add an edge of the statement whose edges are being found
static void add_edge(builder* b, edge_kind kind, size_t target)
{
    if (b->edge_count == b->edge_cap) {
        b->edge_cap = b->edge_cap == 0 ? 256 : b->edge_cap * 2;
        b->edges = (stmt_edge*)xrealloc(b->edges, alloc_mul(b->edge_cap, sizeof(stmt_edge)));
    }
    stmt_edge* edge = &b->edges[b->edge_count++];
    edge->kind = kind;
    edge->target = target;
}


// Add an edge on to the statement 'next', or the end of the program if
// there is none
static void add_next(builder* b, edge_kind kind, size_t next)
{
    if (next == NO_STMT) {
        add_edge(b, edge_exit, NO_STMT);
    } else {
        add_edge(b, kind, next);
    }
}


// Add an edge to the line that 'expr', an e_lineno, refers to, or an error
// if it does not exist
static void add_jump(builder* b, edge_kind kind, const ast_expr* expr)
{
    assert(expr->tag == e_lineno);
    const ast_line* target = expr->analysis.target;
    if (target) {
        assert(target->analysis.owner == b->prog);
        add_edge(b, kind, b->line_first[target->analysis.index]);
    } else {
        add_edge(b, edge_error, NO_STMT);
    }
}


// Find the edges of the statement with 'index'
static void find_edges(builder* b, size_t index)
{
    const ast_stmt* stmt = b->stmts[index].stmt;
    size_t next = b->stmts[index].after;
    b->stmts[index].first_edge = b->edge_count;
    switch (stmt->tag) {
        case s_GOTO:
            add_jump(b, edge_goto, stmt->param.items[0]);
            break;
        case s_GOSUB:
            add_jump(b, edge_call, stmt->param.items[0]);
            add_next(b, edge_resume, next);
            break;
        case s_ON_GOTO:
            for (size_t i = 1; i < stmt->param.count; ++i) {
                add_jump(b, edge_goto, stmt->param.items[i]);
            }
            add_next(b, edge_fall, next);
            break;
        case s_ON_GOSUB:
            for (size_t i = 1; i < stmt->param.count; ++i) {
                add_jump(b, edge_call, stmt->param.items[i]);
            }
            add_next(b, edge_resume, next);
            break;
        case s_IF:
            // The body follows IF in program order, and is the rest of the line
            add_next(b, edge_true, stmt->src.body.count > 0 ? index + 1 : next);
            add_next(b, edge_false, next);
            break;
        case s_NEXT:
            add_edge(b, edge_loop, NO_STMT);
            add_next(b, edge_done, next);
            break;
        case s_RETURN:
            add_edge(b, edge_return, NO_STMT);
            break;
        case s_RUN:
            if (stmt->param.count > 0) {
                add_jump(b, edge_run, stmt->param.items[0]);
            } else {
                add_edge(b, edge_run, 0);
            }
            break;
        case s_END:
        case s_STOP:
        case s_NEW:
        case s_LIST:
            add_edge(b, edge_exit, NO_STMT);
            break;
        case s_CONT:
            // In a running program, CONT goes on where the program is, which
            // is at CONT itself, so it never ends, as on the C64
            add_edge(b, edge_cont, index);
            break;
        case s_LOAD:
            // LOAD runs the next program of the program complex, keeping the
            // variables; this program ends here
            add_edge(b, edge_exit, NO_STMT);
            break;
        case s_fatal:
            add_edge(b, edge_error, NO_STMT);
            break;
        case s_nop:
        case s_CLOSE:
        case s_CLR:
        case s_CMD:
        case s_DEF:
        case s_DATA:
        case s_DIM:
        case s_FOR:
        case s_GET:
        case s_GET_hash:
        case s_INPUT:
        case s_INPUT_hash:
        case s_LET:
        case s_OPEN:
        case s_POKE:
        case s_PRINT:
        case s_PRINT_hash:
        case s_READ:
        case s_RESTORE:
        case s_SAVE:
        case s_SYS:
        case s_SYSTEM:
        case s_VERIFY:
        case s_WAIT:
            add_next(b, edge_fall, next);
            break;
        case s_undefined:
        case s_end_of_values:
        default:
            panic("build_cfg(): statement with the bad tag $I", (integer)stmt->tag);
    }
    b->stmts[index].edge_count = b->edge_count - b->stmts[index].first_edge;
}


// Whether a block must end after the statement with 'index': it does
// anything but go on to the next statement
static bool ends_block(const builder* b, size_t index)
{
    const stmt_entry* entry = &b->stmts[index];
    if (entry->edge_count != 1) {
        return true;
    }
    const stmt_edge* edge = &b->edges[entry->first_edge];
    return edge->kind != edge_fall || edge->target != index + 1;
}


// Mark the statements that begin a block
static void find_leaders(builder* b)
{
    if (b->count > 0) {
        b->stmts[0].leader = true;
    }
    for (size_t i = 0; i < b->count; ++i) {
        const stmt_entry* entry = &b->stmts[i];
        for (size_t e = 0; e < entry->edge_count; ++e) {
            const stmt_edge* edge = &b->edges[entry->first_edge + e];
            if (edge->kind != edge_fall && edge->target != NO_STMT) {
                b->stmts[edge->target].leader = true;
            }
        }
        // Where NEXT goes on, and RETURN, though that is also edge_resume
        stmt_tag tag = entry->stmt->tag;
        if ((tag == s_FOR || tag == s_GOSUB || tag == s_ON_GOSUB) && entry->after != NO_STMT) {
            b->stmts[entry->after].leader = true;
        }
    }
}


// Whether a block begins with the statement with 'index'
static bool begins_block(const builder* b, size_t index)
{
    return b->stmts[index].leader || index == 0 || ends_block(b, index - 1);
}


// Make the blocks of 'cfg' from the statements of 'b', and set the block of
// every statement
static void make_blocks(const builder* b, ast_cfg* cfg)
{
    size_t count = 0;
    for (size_t i = 0; i < b->count; ++i) {
        if (begins_block(b, i)) {
            ++count;
        }
    }
    cfg->count = count;
    cfg->blocks = region_array(&cfg->region, ast_basic_block*, count);

    size_t i = 0;
    for (size_t n = 0; n < count; ++n) {
        size_t first = i;
        do {
            ++i;
        } while (i < b->count && !begins_block(b, i));
        ast_basic_block* block = region_object(&cfg->region, ast_basic_block);
        block->index = n;
        block->count = i - first;
        block->stmts = region_array(&cfg->region, ast_stmt*, block->count);
        for (size_t k = 0; k < block->count; ++k) {
            ast_stmt* stmt = b->stmts[first + k].stmt;
            block->stmts[k] = stmt;
            stmt->analysis.block = block;
        }
        cfg->blocks[n] = block;
    }
    assert(i == b->count);
}


// Give every block the edges of its last statement, and set where blocks
// are return points
static void make_edges(const builder* b, ast_cfg* cfg)
{
    size_t index = 0;
    for (size_t n = 0; n < cfg->count; ++n) {
        ast_basic_block* block = cfg->blocks[n];
        index += block->count;
        const stmt_entry* entry = &b->stmts[index - 1];
        assert(entry->stmt == block->stmts[block->count - 1]);
        block->edge_count = entry->edge_count;
        block->edges = region_array(&cfg->region, ast_edge, entry->edge_count);
        for (size_t e = 0; e < entry->edge_count; ++e) {
            const stmt_edge* edge = &b->edges[entry->first_edge + e];
            block->edges[e].kind = edge->kind;
            if (edge->target != NO_STMT) {
                ast_basic_block* target = b->stmts[edge->target].stmt->analysis.block;
                assert(target->stmts[0] == b->stmts[edge->target].stmt);
                block->edges[e].target = target;
                ++target->predecessors;
            }
        }
    }
    for (size_t i = 0; i < b->count; ++i) {
        const stmt_entry* entry = &b->stmts[i];
        stmt_tag tag = entry->stmt->tag;
        if ((tag == s_FOR || tag == s_GOSUB || tag == s_ON_GOSUB) && entry->after != NO_STMT) {
            b->stmts[entry->after].stmt->analysis.block->return_point_of = entry->stmt;
        }
    }
}


// Find the control flow graph of 'prog'
void build_cfg(ast_prog* prog)
{
    ast_cfg* cfg = &prog->analysis.cfg;
    region_free_all(&cfg->region);
    cfg->count = 0;
    cfg->blocks = NULL;
    cfg->built = true;

    builder b;
    b.prog = prog;
    b.stmts = NULL;
    b.count = 0;
    b.cap = 0;
    b.line_first = xmalloc_array(size_t, prog->lines.count);
    b.edges = NULL;
    b.edge_count = 0;
    b.edge_cap = 0;
    for (size_t i = 0; i < prog->lines.count; ++i) {
        const ast_line* line = prog->lines.items[i];
        assert(line->stmts.count > 0);
        b.line_first[i] = b.count;
        add_stmts(&b, &line->stmts);
    }
    for (size_t i = 0; i < b.count; ++i) {
        if (b.stmts[i].after == b.count) {
            b.stmts[i].after = NO_STMT;
        }
    }
    for (size_t i = 0; i < b.count; ++i) {
        find_edges(&b, i);
    }
    find_leaders(&b);
    make_blocks(&b, cfg);
    make_edges(&b, cfg);

    xfree(b.edges);
    xfree(b.line_first);
    xfree(b.stmts);
    analyse_stack(prog);
}


//=============================================================================
//  Dump
//=============================================================================

// The name of an edge kind
const char* edge_name(edge_kind kind)
{
    switch (kind) {
        case edge_undefined : return "(undefined)";
        case edge_fall      : return "fall";
        case edge_goto      : return "goto";
        case edge_true      : return "true";
        case edge_false     : return "false";
        case edge_loop      : return "loop";
        case edge_done      : return "done";
        case edge_call      : return "call";
        case edge_resume    : return "resume";
        case edge_return    : return "return";
        case edge_run       : return "run";
        case edge_cont      : return "cont";
        case edge_exit      : return "exit";
        case edge_error     : return "error";
        default             : return "(bad)";
    }
}


// The statement after the statement 'k' of 'block' in program order, NULL if
// none
static const ast_stmt* stmt_after(const ast_cfg* cfg, const ast_basic_block* block, size_t k)
{
    if (k + 1 < block->count) {
        return block->stmts[k + 1];
    }
    if (block->index + 1 < cfg->count) {
        return cfg->blocks[block->index + 1]->stmts[0];
    }
    return NULL;
}


// Write the text of 'stmt' as it is in its line, up to 'next', the statement
// after it, if that is in the same line. GOTO first in the body of IF, as
// after THEN with a line number, has no keyword of its own, so it is added
static void put_stmt_text(ostream* out, const ast_stmt* stmt, const ast_stmt* next)
{
    const char* source = stmt->line->source;
    size_t begin = stmt->source_pos;
    size_t end = next && next->line == stmt->line ? next->source_pos : strlen(source);
    if (stmt->tag == s_nop) {
        // It has no position: skip the line number
        while (begin < end && (is_digit(source[begin]) || source[begin] == ' ')) {
            ++begin;
        }
    }
    while (end > begin && (source[end - 1] == ' ' || source[end - 1] == ':')) {
        --end;
    }
    if (stmt->tag == s_GOTO && !(begin < end && is_alpha(source[begin]))) {
        oputz(out, "GOTO ");
    }
    oputr(out, range_n(source + begin, end - begin));
}


// The number of digits of 'lineno'
static size_t digits(line_number lineno)
{
    size_t count = 1;
    while (lineno >= 10) {
        lineno /= 10;
        ++count;
    }
    return count;
}


// Write 'count' spaces
static void put_spaces(ostream* out, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        oputc(out, ' ');
    }
}


// Write the heading of 'block': where it is entered from
static void put_heading(ostream* out, const ast_cfg* cfg, const ast_basic_block* block)
{
    oprint(out, "B$N ", block->index);
    const char* separator = " ";
    if (block->index == 0) {
        oputz(out, " start");
        separator = "; ";
    }
    size_t found = 0;
    for (size_t n = 0; n < cfg->count; ++n) {
        const ast_basic_block* from = cfg->blocks[n];
        for (size_t e = 0; e < from->edge_count; ++e) {
            if (from->edges[e].target == block) {
                oputz(out, found == 0 ? separator : ", ");
                if (found == 0) {
                    oputz(out, "from ");
                }
                oprint(out, "B$N", n);
                ++found;
                break;
            }
        }
    }
    if (found > 0) {
        separator = "; ";
    }
    const ast_stmt* stmt = block->return_point_of;
    if (stmt) {
        oputz(out, separator);
        oputz(out, "return point of ");
        oputz(out, stmt->tag == s_ON_GOSUB ? "ON ... GOSUB" : ast_stmt_name(stmt->tag));
        oprint(out, " in line $L", stmt->line->lineno);
    } else if (block->index != 0 && found == 0) {
        oputz(out, " unreachable");
    }
    oputc(out, '\n');
}


// Write the edges of 'block', indented by 'indent'
static void put_edges(ostream* out, const ast_basic_block* block, size_t indent)
{
    put_spaces(out, indent);
    for (size_t e = 0; e < block->edge_count; ++e) {
        const ast_edge* edge = &block->edges[e];
        if (e > 0) {
            oputz(out, "   ");
        }
        oputz(out, edge_name(edge->kind));
        if (edge->target) {
            oprint(out, " -> B$N", edge->target->index);
        } else if (edge->kind == edge_loop || edge->kind == edge_return) {
            oputz(out, " -> ?");
        }
    }
    oputc(out, '\n');
}


// Write the control flow graph of 'prog'
void dump_cfg(char_buffer* out, const ast_prog* prog)
{
    const ast_cfg* cfg = &prog->analysis.cfg;
    assert(cfg->built);
    ostream os;
    cbuf_ostream(&os, out);
    size_t width = 0;
    for (size_t i = 0; i < prog->lines.count; ++i) {
        size_t w = digits(prog->lines.items[i]->lineno);
        width = w > width ? w : width;
    }
    for (size_t n = 0; n < cfg->count; ++n) {
        const ast_basic_block* block = cfg->blocks[n];
        put_heading(&os, cfg, block);
        const ast_line* line = NULL;
        for (size_t k = 0; k < block->count; ++k) {
            const ast_stmt* stmt = block->stmts[k];
            put_spaces(&os, 4);
            if (stmt->line != line) {
                line = stmt->line;
                oprint(&os, "$L", line->lineno);
                put_spaces(&os, width - digits(line->lineno) + 2);
            } else {
                put_spaces(&os, width + 2);
            }
            put_stmt_text(&os, stmt, stmt_after(cfg, block, k));
            oputc(&os, '\n');
        }
        put_edges(&os, block, 4 + width + 2);
    }
}
