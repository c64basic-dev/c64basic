#include <common.h>
#include <parser/ast.h>
#include <parser/error.h>
#include <parser/init.h>
#include <parser/lex.h>
#include <parser/parse.h>
#include <parser/token.h>
#include <runtime.h>
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>


// Get normalized name           TODO: move to COMMON
static ustring normalize(ustring used_name)
{
    assert(used_name->text.len > 0);
    char buf[2];
    buf[0] = to_upper(used_name->text.str[0]);
    if (used_name->text.len == 1) {
        return ustr_get_n(buf, 1);
    } else {
        buf[1] = to_upper(used_name->text.str[1]);
        return ustr_get_n(buf, 2);
    }
}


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
        parse_error_lineno();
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
    static const line_number max_line_number = NO_LINE_NUMBER - 1;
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


static ast_expr* parse_varref(void)
{
    if (parser.lex.tag != t_identifier) {
        parse_error_syntax();
    }

    ustring used_name = ustr_get_r(cbuf_getr(&parser.lex.no_spaces));
    ustring normalized = normalize(used_name);
    assert(used_name->text.len > 0);
    assert(normalized->text.len > 0);
    next();

    varref_type vtype = v_float;
    result_type rtype = r_number;
    switch (parser.lex.tag) {
        case t_percent:
            vtype = v_integer;
            next();
            break;
        case t_dollar:
            vtype = v_string;
            rtype = r_string;
            next();
            break;
        default:
            break;
    }

    if (parser.lex.tag == t_paren_open) {
        switch (vtype) {
            case v_float  : vtype = v_float_array; break;
            case v_integer: vtype = v_integer_array; break;
            case v_string : vtype = v_string_array; break;
            default       : assert(false); break;
        }
        next();
    }

    ast_expr* expr = ast_new_expr(e_varref, rtype);
    expr->u.varref.used_name = used_name;
    expr->u.varref.normalized = normalized;
    expr->u.varref.type  = vtype;

    return expr;
}


static ast_expr* parse_literal_float(void)
{
    ast_expr* expr = ast_new_expr(e_number, r_number);

    const char* begin = cbuf_getz(&parser.lex.no_spaces);
    char* end = NULL;
    double value = strtod(begin, &end);
    expr->u.number.value = value;
    integer int_value = (integer)value;
    if ((floating)int_value == value) {
        expr->u.number.int_val.got_int = true;
        expr->u.number.int_val.got_value = true;
        expr->u.number.int_val.value = int_value;
        expr->u.number.int_val.min_value = int_value;
        expr->u.number.int_val.max_value = int_value;
    }

    next();
    return expr;
}


static ast_expr* parse_literal_int(void)
{
    ast_expr* expr = ast_new_expr(e_number, r_number);

    uint64_t value;
    if (dec_to_uint64(&value, cbuf_getr(&parser.lex.no_spaces)) != dec_ok) {
        parse_error_syntax();
    }
    expr->u.number.value = (floating)value;
    expr->u.number.int_val.got_int = true;
    expr->u.number.int_val.got_value = true;
    expr->u.number.int_val.value = value;
    expr->u.number.int_val.min_value = value;
    expr->u.number.int_val.max_value = value;

    next();
    return expr;
}


static ast_expr* parse_literal_str(void)
{
    char_range utf8_range = parser.lex.text;
    assert(utf8_range.len > 0 && utf8_range.str[0] == '"');
    --utf8_range.len;
    ++utf8_range.str;
    if (utf8_range.len > 0 && utf8_range.str[utf8_range.len-1] == '"') {
        --utf8_range.len;
    }
    size_t len = utf8_range.len;
    const char* str = utf8_range.str;
    size_t code_count = 0;
    while (len) {
        codepoint code;
        size_t size = utf8_decode(&code, str, len);
        if (size == 0) {
            // TODO: move position, so the caret points to offending unit sequence
            parse_error("String is not valid UTF-8");
        }
      len -= size;
        str += size;
        ++code_count;
    }

    ast_expr* expr = ast_new_expr(e_string, r_string);
    expr->u.string.got_value = true;
    expr->u.string.value = utf8_range;
    expr->u.string.min_units = utf8_range.len;
    expr->u.string.max_units = utf8_range.len;
    expr->u.string.min_codes = code_count;
    expr->u.string.max_codes = code_count;

    return expr;
}


static ast_expr* parse_expr(void)
{
    ast_expr* expr = ast_new_expr(e_undefined, r_undefined);
    switch (parser.lex.tag) {
        case t_literal_float:
            return parse_literal_float();
        case t_literal_int:
            return parse_literal_int();
        case t_literal_str:
            return parse_literal_str();
        default:
            parse_error_syntax();
            break;
    }

    return expr;
}


static ast_statement* parse_assignment(void)
{
    assert(parser.lex.tag == t_identifier);
    ast_statement* stmt = ast_new_statement(s_LET);
    ast_expr* destdination = parse_varref();
    assert(destdination->u.varref.type == v_float       // TODO: handle indexed references
        || destdination->u.varref.type == v_integer
        || destdination->u.varref.type == v_string);
    ast_add_expr(&stmt->param, destdination);
    if (parser.lex.tag != t_eq) {
        parse_error_syntax();
    }
    ast_add_expr(&stmt->param, parse_expr());
    return stmt;
}


// RUN may have a single parameter with line number
static ast_statement* parse_RUN(void)
{
    ast_statement* stmt = ast_new_statement(s_RUN);
    next();
    line_number lineno = parse_optional_lineno();
    if (lineno != NO_LINE_NUMBER) {
        ast_add_expr(&stmt->param, ast_new_lineno(lineno));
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


static ast_statement* parse_LET(void)
{
    next();
    if (parser.lex.tag != t_identifier) {
        parse_error_syntax();
    }
    return parse_assignment();
}


// Parses all statements on the line
static void parse_all_statements(void)
{
    while (parser.lex.tag != t_eol) {
        ast_statement* stmt = NULL;
        switch (parser.lex.tag) {
            case t_identifier:
                stmt = parse_assignment();
                break;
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
            case t_LET:
                stmt = parse_LET();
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
                parse_error_syntax();
                return;
        }
        ast_add_statement(&parser.parse.line->statements, stmt);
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
