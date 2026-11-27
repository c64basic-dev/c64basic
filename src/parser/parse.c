#include "parser/ast.h"
#include "runtime/ostream.h"
#include <runtime.h>
#include <common.h>
#include <parser/error.h>
#include <parser/init.h>
#include <parser/lex.h>
#include <parser/parse.h>
#include <assert.h>


// Advance to next token
static void next(void)
{
    lex_next();
}


// Checks end-of-statement is reached
static void end_of_statement(void)
{
    if (parser.lex.tag != t_colon && parser.lex.tag != t_eol) {
        parse_error("Statement expected to be ended");
    }
}


// Get mandatory line number
static line_number parse_lineno(void)
{
    char_range text = cbuf_getr(&parser.lex.no_spaces);
    line_number lineno = 0;
    dec_to_result result = dec_to_uint64(&lineno, text);
    if (result == dec_ok && lineno == NO_LINE_NUMBER) {
        result = dec_too_big;
    }
    if (result != dec_ok) {
        error_lineno();
    }
    next();
    return lineno;
}


// Parse optional line number, NO_LINE_NUMBER if not present
static line_number parse_optional_lineno(void)
{
    return (parser.lex.tag == t_line_number)
        ? parse_lineno()
        : NO_LINE_NUMBER;
}


// Always adds two-parameter pair of to-from
static void parse_optional_lineno_range(ast_statement* stmt)
{
    static const size_t max_line_number = NO_LINE_NUMBER - 1;
    line_number from = parse_optional_lineno();
    if (from == NO_LINE_NUMBER) {
        from = 0;
    }
    line_number to = max_line_number;
    if (parser.lex.tag == t_minus) {
        next();
        // If no ending number, NO_LINE_NUMBER is the highest possible line number
        to = parse_optional_lineno();
        if (to == NO_LINE_NUMBER) {
            to = max_line_number;
        }
    }
    ast_add_expr(&stmt->param, ast_new_lineno(from));
    ast_add_expr(&stmt->param, ast_new_lineno(to));
}


// Creates statement with no parameters, eg. END
static ast_statement* parse_simple(statement_tag tag)
{
    ast_statement* stmt = ast_new_statement(tag);
    next();
    end_of_statement();
    return stmt;
}


// RUN may have a single parameter with line number
static ast_statement* parse_RUN(void)
{
    ast_statement* stmt = ast_new_statement(s_RUN);
    next();
    line_number lineno = parse_optional_lineno();
    if (lineno != NO_LINE_NUMBER) {
        ast_expr* expr = ast_new_lineno(lineno);
        ast_add_expr(&stmt->param, expr);
    }
    end_of_statement();
    return stmt;
}


// Create LIST statement
static ast_statement* parse_LIST(void)
{
    ast_statement* stmt = ast_new_statement(s_LIST);
    next();
    parse_optional_lineno_range(stmt);
    end_of_statement();
    return stmt;
}


// Parses all statements on the line
static void parse_all_statements(void)
{
    while (parser.lex.tag != t_eol) {
        ast_statement* stmt = NULL;
        switch (parser.lex.tag) {
            case t_colon:
                next();
                break;
            case t_CLR:
                stmt = parse_simple(s_CLR);
                break;
            case t_CONT:
                stmt = parse_simple(s_CONT);
                break;
            case t_END:
                stmt = parse_simple(s_END);
                break;
            case t_LIST:
                stmt = parse_LIST();
                break;
            case t_RESTORE:
                stmt = parse_simple(s_RESTORE);
                break;
            case t_REM:
                return;
            case t_RETURN:
                stmt = parse_simple(s_RETURN);
                break;
            case t_RUN:
                stmt = parse_RUN();
                break;
            case t_STOP:
                stmt = parse_simple(s_STOP);
                break;
            default:
                error_syntax();
                return;
        }
        ast_add_statement(stmt);
    }
}


// Parse line
ast_line* parse_line(const char* source)
{
    ast_start(source);
    lex_start(parser.parse.line->source);
    next();
    parser.parse.line->lineno = parse_optional_lineno();
    parse_all_statements();
    ast_line* line = parser.parse.line;
    parser.parse.line = NULL;
    return line;
}
