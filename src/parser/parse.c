#include <ast.h>
#include <common.h>
#include <parser/error.h>
#include <parser/init.h>
#include <parser/lex.h>
#include <parser/parse.h>
#include <parser/token.h>
#include <runtime.h>
#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>


// Advance to next token
static void next(void)
{
    lex_next();
}


// Checks end-of-statement is reached
static void end_of_stmt(void)
{
    if (parser.lex.tag != t_colon && parser.lex.tag != t_eol) {
        parse_error("':' or end of line expected");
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


// Always adds two-parameter pair of from-to. As on the C64, a single line
// number without '-' is a range of that line only
static void parse_optional_lineno_range(ast_stmt* stmt)
{
    static const line_number max_line_number = NO_LINE_NUMBER - 1;
    line_number from = parse_optional_lineno();
    line_number to = from;
    if (from == NO_LINE_NUMBER) {
        from = 0;
        to = max_line_number;
    }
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
static ast_stmt* parse_simple(stmt_tag tag)
{
    ast_stmt* stmt = ast_new_stmt(tag);
    next();
    end_of_stmt();
    return stmt;
}


static ast_expr* parse_expr(void);


// Offset of the current token in the line's source
static size_t source_pos(void)
{
    return (size_t)(parser.lex.text.str - parser.parse.line->source);
}


// Stops with an error unless the expression has the expected type
static void check_type(const ast_expr* expr, result_type expected)
{
    if (expr->result != expected) {
        switch (expected) {
            case r_number: parse_error_at(expr->source_pos, "Type mismatch: number expected"); break;
            case r_string: parse_error_at(expr->source_pos, "Type mismatch: string expected"); break;
            default      : assert(false); break;
        }
    }
}


// Built-in function: its token and node. The type of its value and of its
// arguments are in the description of the node, see <ast/info.h>
typedef struct {
    token_tag   token;
    expr_tag    tag;
} builtin_function;


// All built-in functions
static const builtin_function builtin_functions[] = {
    { t_ABS,           e_ABS },
    { t_ASC,           e_ASC },
    { t_ATN,           e_ATN },
    { t_CHR_dollar,    e_CHR_dollar },
    { t_COS,           e_COS },
    { t_ENV_dollar,    e_ENV_dollar },
    { t_EXP,           e_EXP },
    { t_FRE,           e_FRE },
    { t_INT,           e_INT },
    { t_LEFT_dollar,   e_LEFT_dollar },
    { t_LEN,           e_LEN },
    { t_LOG,           e_LOG },
    { t_MID_dollar,    e_MID_dollar },
    { t_PEEK,          e_PEEK },
    { t_POS,           e_POS },
    { t_RIGHT_dollar,  e_RIGHT_dollar },
    { t_RND,           e_RND },
    { t_SGN,           e_SGN },
    { t_SIN,           e_SIN },
    { t_SQR,           e_SQR },
    { t_STR_dollar,    e_STR_dollar },
    { t_TAN,           e_TAN },
    { t_USR,           e_USR },
    { t_VAL,           e_VAL },
};


// Built-in function for the token, NULL if none
static const builtin_function* find_builtin_function(token_tag token)
{
    for (size_t i = 0; i < elements(builtin_functions); ++i) {
        if (builtin_functions[i].token == token) {
            return &builtin_functions[i];
        }
    }
    return NULL;
}


// Parses a comma-separated list of expressions whose types are given by
// 'types', as described in <ast/info.h>, with only 'N', 'S', '?' and '|':
// one character per expression, and the expressions after a '|' may be left
// out. Stops at the first token after
// the list, which the caller checks
static void parse_typed_list(ast_expr_array* array, const char* types)
{
    bool optional = false;
    size_t parsed = 0;      // 'array' may already hold other parameters
    for (const char* type = types; *type; ++type) {
        if (*type == '|') {
            optional = true;
            continue;
        }
        if (parsed == 0) {
            if (optional && (parser.lex.tag == t_paren_close
                          || parser.lex.tag == t_colon
                          || parser.lex.tag == t_eol)) {
                return;
            }
        } else if (parser.lex.tag == t_comma) {
            next();
        } else if (optional) {
            return;
        } else {
            parse_error_syntax();
        }
        ast_expr* expr = parse_expr();
        switch (*type) {
            case 'N':
                check_type(expr, r_number);
                break;
            case 'S':
                check_type(expr, r_string);
                break;
            case '?':
                break;
            default:
                assert(false);
                break;
        }
        ast_add_expr(array, expr);
        ++parsed;
    }
}


// Parses the arguments of a function call, including the parentheses, with
// types as for parse_typed_list()
static void parse_func_arguments(ast_expr_array* array, const char* types)
{
    if (parser.lex.tag != t_paren_open) {
        parse_error_syntax();
    }
    next();
    parse_typed_list(array, types);
    if (parser.lex.tag != t_paren_close) {
        parse_error_syntax();
    }
    next();
}


// Parses a call of a built-in function
static ast_expr* parse_builtin_function(const builtin_function* func)
{
    const ast_expr_info* info = ast_expr_info_of(func->tag);
    assert(info->result == 'N' || info->result == 'S');
    ast_expr* expr = ast_new_expr(func->tag, info->result == 'S' ? r_string : r_number);
    next();
    parse_func_arguments(&expr->arguments, info->arguments);
    return expr;
}


// Parses expressions separated by ',' up to and including ')'. The '(' has
// not been read yet
static void parse_expr_list(ast_expr_array* array)
{
    assert(parser.lex.tag == t_paren_open);
    do {
        next();     // Past '(' or ','
        ast_expr* expr = parse_expr();
        check_type(expr, r_number);
        ast_add_expr(array, expr);
    } while (parser.lex.tag == t_comma);
    if (parser.lex.tag != t_paren_close) {
        parse_error_syntax();
    }
    next();
}


// Parses a variable reference, with indices if it is an array. Used both
// where an array is indexed and in DIM
static ast_expr* parse_varref(void)
{
    if (parser.lex.tag != t_identifier) {
        parse_error_syntax();
    }

    size_t pos = source_pos();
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

    ast_expr* expr = ast_new_expr(e_varref, rtype);
    expr->source_pos = pos;
    expr->src.varref.used_name = used_name;
    expr->src.varref.normalized = normalized;

    if (parser.lex.tag == t_paren_open) {
        switch (vtype) {
            case v_float  : vtype = v_float_array; break;
            case v_integer: vtype = v_integer_array; break;
            case v_string : vtype = v_string_array; break;
            default       : assert(false); break;
        }
        parse_expr_list(&expr->arguments);
    }
    expr->src.varref.type = vtype;
    expr->src.varref.key = ast_varref_key(&expr->src.varref);

    return expr;
}


// The reserved variable that 'varref' is, e_undefined if none: TI and ST, of
// floating point, and TI$. As on the C64, only the first two characters of
// a name count, so TIME is TI too. TI%, ST$ and arrays are plain variables
static expr_tag reserved_variable(const ast_expr* varref)
{
    const ustring name = varref->src.varref.normalized;
    switch (varref->src.varref.type) {
        case v_float:
            return equals_rz(name->text, "TI") ? e_TI
                 : equals_rz(name->text, "ST") ? e_ST : e_undefined;
        case v_string:
            return equals_rz(name->text, "TI") ? e_TI_dollar : e_undefined;
        default:
            return e_undefined;
    }
}


// Stops with an error if 'varref' is a reserved variable, which 'what'
// cannot be
static void check_not_reserved(const ast_expr* varref, const char* what)
{
    expr_tag reserved = reserved_variable(varref);
    if (reserved != e_undefined) {
        parse_error_at(varref->source_pos, "$Z is a reserved variable, so it cannot be $Z",
                       ast_expr_name(reserved), what);
    }
}


// A reserved variable read in an expression as its own node, or 'varref'
// as it is
static ast_expr* reserved_or_varref(ast_expr* varref)
{
    expr_tag reserved = reserved_variable(varref);
    if (reserved == e_undefined) {
        return varref;
    }
    ast_expr* expr = ast_new_expr(reserved, reserved == e_TI_dollar ? r_string : r_number);
    expr->source_pos = varref->source_pos;
    return expr;
}


// Sets 'number' to the constant integer 'value'. 'value' as floating may be
// rounded, as a double cannot hold all 64-bit integers
static void set_integer(ast_known_number* number, integer value)
{
    number->got_value = true;
    number->value = (floating)value;
    number->int_val.good = true;
    number->int_val.got_value = true;
    number->int_val.value = value;
    number->int_val.min_value = value;
    number->int_val.max_value = value;
}


// Sets 'number' to the constant 'value', and records it as an integer too if
// it has an integer value
static void set_number(ast_known_number* number, floating value)
{
    // The cast is undefined outside the range of 'integer', -2^63 to 2^63
    if (value >= (floating)INTEGER_MIN && value < -(floating)INTEGER_MIN) {
        integer int_value = (integer)value;
        if ((floating)int_value == value) {
            set_integer(number, int_value);
            return;
        }
    }
    number->got_value = true;
    number->value = value;
}


// A number too large for 'floating' is an overflow, as it is on the C64
// when the number is read, though the limit is much higher
static ast_expr* parse_literal_float(void)
{
    floating number = strtod(cbuf_getz(&parser.lex.no_spaces), NULL);
    if (number == HUGE_VAL || number == -HUGE_VAL) {
        parse_error("Overflow: the number is too large");
    }
    ast_expr* expr = ast_new_expr(e_number, r_number);
    set_number(&expr->known.number, number);
    next();
    return expr;
}


static ast_expr* parse_literal_int(void)
{
    // ".", "5.", "1E" and "1E+" are integers to the lexer, but not plain
    // digits; they and integers too big for 'integer' are read as floats
    uint64_t value;
    if (dec_to_uint64(&value, cbuf_getr(&parser.lex.no_spaces)) != dec_ok
        || value > (uint64_t)INTEGER_MAX) {
        return parse_literal_float();
    }

    ast_expr* expr = ast_new_expr(e_number, r_number);
    set_integer(&expr->known.number, (integer)value);

    next();
    return expr;
}


// Text of a string token without its quotes; the closing one may be left out
static char_range unquote(char_range text)
{
    assert(text.len > 0 && text.str[0] == '"');
    --text.len;
    ++text.str;
    if (text.len > 0 && text.str[text.len - 1] == '"') {
        --text.len;
    }
    return text;
}


// Number of code points in 'text', which is part of the current token. Stops
// with an error if it is not valid UTF-8
static size_t count_codes(char_range text)
{
    size_t len = text.len;
    const char* str = text.str;
    size_t code_count = 0;
    while (len) {
        codepoint code;
        size_t size = utf8_decode(&code, str, len);
        if (size == 0) {
            parse_error_at((size_t)(str - parser.parse.line->source),
                "String is not valid UTF-8");
        }
        len -= size;
        str += size;
        ++code_count;
    }
    return code_count;
}


static ast_expr* parse_literal_str(void)
{
    char_range utf8_range = unquote(parser.lex.text);
    size_t code_count = count_codes(utf8_range);

    ast_expr* expr = ast_new_expr(e_string, r_string);
    expr->known.string.got_value = true;
    expr->known.string.value = utf8_range;
    expr->known.string.min_units = utf8_range.len;
    expr->known.string.max_units = utf8_range.len;
    expr->known.string.min_codes = code_count;
    expr->known.string.max_codes = code_count;

    next();
    return expr;
}


// Value of pi, the C64's π token
#define PI_VALUE 3.14159265358979323846


// Precedence of operators, as in the operator table of the C64 BASIC ROM.
// Higher binds harder; 0 is not a binary operator
enum {
    prec_none           = 0,
    prec_OR             = 0x46,
    prec_AND            = 0x50,
    prec_NOT            = 0x5A,     // Unary, lower than the relational operators
    prec_relational     = 0x64,
    prec_add            = 0x79,
    prec_mul            = 0x7B,
    prec_unary_minus    = 0x7D,     // Lower than '^': -2^2 is -4
    prec_power          = 0x7F,
};


// Precedence of the binary operator 'tag', prec_none if not one
static int binary_precedence(token_tag tag)
{
    switch (tag) {
        case t_OR   : return prec_OR;
        case t_AND  : return prec_AND;
        case t_lt   :
        case t_eq   :
        case t_gt   : return prec_relational;
        case t_plus :
        case t_minus: return prec_add;
        case t_mul  :
        case t_div  : return prec_mul;
        case t_caret: return prec_power;
        default     : return prec_none;
    }
}


static ast_expr* parse_expr_prec(int min_prec);


// Creates a unary operator node with 'operand' as its sub-expression
static ast_expr* new_unary(expr_tag tag, result_type result, size_t pos, ast_expr* operand)
{
    ast_expr* expr = ast_new_expr(tag, result);
    expr->source_pos = pos;
    ast_add_expr(&expr->arguments, operand);
    return expr;
}


// Creates a binary operator node, which begins where 'left' begins
static ast_expr* new_binary(expr_tag tag, result_type result, ast_expr* left, ast_expr* right)
{
    ast_expr* expr = ast_new_expr(tag, result);
    expr->source_pos = left->source_pos;
    ast_add_expr(&expr->arguments, left);
    ast_add_expr(&expr->arguments, right);
    return expr;
}


// Parses the name of a function defined by DEF FN, and the '(' after it.
// Returns an e_FN node without its argument
static ast_expr* parse_fn_name(void)
{
    if (parser.lex.tag != t_identifier) {
        parse_error("Function name expected after FN");
    }
    size_t pos = source_pos();
    ustring used_name = ustr_get_r(cbuf_getr(&parser.lex.no_spaces));
    next();
    if (parser.lex.tag == t_dollar || parser.lex.tag == t_percent) {
        parse_error("A function name cannot end in '$$' or '%'");
    }
    if (parser.lex.tag != t_paren_open) {
        parse_error_syntax();
    }
    next();

    ast_expr* expr = ast_new_expr(e_FN, r_number);
    expr->source_pos = pos;
    expr->src.varref.used_name = used_name;
    expr->src.varref.normalized = normalize(used_name);
    expr->src.varref.type = v_FN;
    expr->src.varref.key = ast_varref_key(&expr->src.varref);
    return expr;
}


// Parses a call of a function defined by DEF FN: FN name(number)
static ast_expr* parse_fn_call(void)
{
    assert(parser.lex.tag == t_FN);
    next();
    ast_expr* expr = parse_fn_name();
    ast_expr* argument = parse_expr();
    check_type(argument, r_number);
    ast_add_expr(&expr->arguments, argument);
    if (parser.lex.tag != t_paren_close) {
        parse_error_syntax();
    }
    next();
    return expr;
}


// Parses an operand: a value, a parenthesized expression, a function call or
// a unary operator with its operand
static ast_expr* parse_operand(void)
{
    size_t pos = source_pos();
    ast_expr* expr = NULL;
    switch (parser.lex.tag) {
        case t_literal_float:
            expr = parse_literal_float();
            break;
        case t_literal_int:
            expr = parse_literal_int();
            break;
        case t_literal_str:
            expr = parse_literal_str();
            break;
        case t_identifier:
            return reserved_or_varref(parse_varref());
        case t_pi:
            expr = ast_new_expr(e_number, r_number);
            set_number(&expr->known.number, PI_VALUE);
            next();
            break;
        case t_paren_open:
            next();
            expr = parse_expr();
            if (parser.lex.tag != t_paren_close) {
                parse_error_syntax();
            }
            next();
            return expr;
        case t_FN:
            expr = parse_fn_call();
            break;
        case t_bad:
            if (!parser.parse.test_syntax || !equals_rz(parser.lex.text, "!")) {
                parse_error_syntax();
            }
            expr = ast_new_expr(e_test, r_number);
            next();
            break;
        case t_plus: {
            // Ignored by the C64, so it applies to strings too
            next();
            ast_expr* operand = parse_expr_prec(prec_unary_minus);
            return new_unary(e_unary_plus, operand->result, pos, operand);
        }
        case t_minus: {
            next();
            ast_expr* operand = parse_expr_prec(prec_unary_minus);
            check_type(operand, r_number);
            return new_unary(e_unary_minus, r_number, pos, operand);
        }
        case t_NOT: {
            next();
            ast_expr* operand = parse_expr_prec(prec_NOT);
            check_type(operand, r_number);
            return new_unary(e_NOT, r_number, pos, operand);
        }
        default: {
            const builtin_function* func = find_builtin_function(parser.lex.tag);
            if (func == NULL) {
                parse_error_syntax();
            }
            expr = parse_builtin_function(func);
            break;
        }
    }
    expr->source_pos = pos;
    return expr;
}


// Parses a relational operator, which on the C64 is any combination of '<',
// '=' and '>', each used once. The usual forms are "<", "=", ">", "<=", ">="
// and "<>"; the others are accepted with a warning: "=<" is "<=", "=>" is
// ">=", "><" is "<>", and all three together are always true
static expr_tag parse_relational_operator(void)
{
    enum { lt = 1, eq = 2, gt = 4 };
    size_t pos = source_pos();
    char spelling[4] = "";
    size_t count = 0;
    unsigned bits = 0;
    for (;;) {
        unsigned bit = 0;
        switch (parser.lex.tag) {
            case t_lt: bit = lt; break;
            case t_eq: bit = eq; break;
            case t_gt: bit = gt; break;
            default  : break;
        }
        if (bit == 0) {
            break;
        }
        if (bits & bit) {
            parse_error_syntax();
        }
        bits |= bit;
        spelling[count++] = parser.lex.text.str[0];
        next();
    }
    spelling[count] = '\0';

    expr_tag tag = e_undefined;
    const char* usual = NULL;
    switch (bits) {
        case lt     : tag = e_lt; usual = "<"; break;
        case eq     : tag = e_eq; usual = "="; break;
        case gt     : tag = e_gt; usual = ">"; break;
        case lt | eq: tag = e_le; usual = "<="; break;
        case gt | eq: tag = e_ge; usual = ">="; break;
        case lt | gt: tag = e_ne; usual = "<>"; break;
        default     : tag = e_always_true; break;
    }
    if (tag == e_always_true) {
        parse_warning_at(pos, "'$Z' is always true", spelling);
    } else if (!equals_zz(spelling, usual)) {
        parse_warning_at(pos, "'$Z' is an unusual way to write '$Z'", spelling, usual);
    }
    return tag;
}


// Parses an expression with binary operators of at least 'min_prec'. All
// binary operators are left-associative, as on the C64: 2^3^2 is 64
static ast_expr* parse_expr_prec(int min_prec)
{
    ast_expr* left = parse_operand();
    for (;;) {
        token_tag token = parser.lex.tag;
        int prec = binary_precedence(token);
        if (prec == prec_none || prec < min_prec) {
            return left;
        }

        if (prec == prec_relational) {
            expr_tag tag = parse_relational_operator();
            ast_expr* right = parse_expr_prec(prec + 1);
            check_type(right, left->result);
            left = new_binary(tag, r_number, left, right);
            continue;
        }

        next();
        ast_expr* right = parse_expr_prec(prec + 1);
        if (token == t_plus && left->result == r_string) {
            check_type(right, r_string);
            left = new_binary(e_concat, r_string, left, right);
            continue;
        }

        check_type(left, r_number);
        check_type(right, r_number);
        expr_tag tag = e_undefined;
        switch (token) {
            case t_OR   : tag = e_OR; break;
            case t_AND  : tag = e_AND; break;
            case t_plus : tag = e_add; break;
            case t_minus: tag = e_sub; break;
            case t_mul  : tag = e_mul; break;
            case t_div  : tag = e_div; break;
            case t_caret: tag = e_power; break;
            default     : assert(false); break;
        }
        left = new_binary(tag, r_number, left, right);
    }
}


// Parses an expression
static ast_expr* parse_expr(void)
{
    return parse_expr_prec(prec_none);
}


static ast_stmt* parse_assignment(void)
{
    assert(parser.lex.tag == t_identifier);
    ast_stmt* stmt = ast_new_stmt(s_LET);
    ast_expr* destination = parse_varref();
    // TI$ sets the clock; TI and ST cannot be set, as on the C64
    if (reserved_variable(destination) == e_TI_dollar) {
        destination = reserved_or_varref(destination);
    } else {
        check_not_reserved(destination, "set");
    }
    ast_add_expr(&stmt->param, destination);
    if (parser.lex.tag != t_eq) {
        parse_error_syntax();
    }
    next();
    ast_expr* value = parse_expr();
    check_type(value, destination->result);
    ast_add_expr(&stmt->param, value);
    end_of_stmt();
    return stmt;
}


// RUN may have a single parameter with line number
static ast_stmt* parse_RUN(void)
{
    ast_stmt* stmt = ast_new_stmt(s_RUN);
    next();
    size_t pos = source_pos();
    line_number lineno = parse_optional_lineno();
    if (lineno != NO_LINE_NUMBER) {
        ast_expr* expr = ast_new_lineno(lineno);
        expr->source_pos = pos;
        ast_add_expr(&stmt->param, expr);
    }
    end_of_stmt();
    return stmt;
}


// Create LIST statement
static ast_stmt* parse_LIST(void)
{
    ast_stmt* stmt = ast_new_stmt(s_LIST);
    next();
    parse_optional_lineno_range(stmt);
    end_of_stmt();
    return stmt;
}


static ast_stmt* parse_LET(void)
{
    next();
    if (parser.lex.tag != t_identifier) {
        parse_error_syntax();
    }
    return parse_assignment();
}


// Statement whose parameters are a typed list as for parse_typed_list(),
// without parentheses, eg. POKE. The types are in its description, see
// <ast/info.h>
static ast_stmt* parse_typed_stmt(stmt_tag tag)
{
    ast_stmt* stmt = ast_new_stmt(tag);
    next();
    parse_typed_list(&stmt->param, ast_stmt_info_of(tag)->param);
    end_of_stmt();
    return stmt;
}


// Adds a comma-separated list of variable references, at least one, to the
// parameters of 'stmt'. With 'clock', as for READ, INPUT and GET, TI$ may be
// one, which sets the clock, as on the C64
static void parse_varref_list(ast_stmt* stmt, bool clock)
{
    for (;;) {
        ast_expr* varref = parse_varref();
        if (clock && reserved_variable(varref) == e_TI_dollar) {
            varref = reserved_or_varref(varref);
        } else {
            check_not_reserved(varref, "used here");
        }
        ast_add_expr(&stmt->param, varref);
        if (parser.lex.tag != t_comma) {
            return;
        }
        next();
    }
}


// Stops with an error unless 'expr' is a simple floating point variable, as
// needed in FOR, NEXT and DEF FN
static void check_simple_float(const ast_expr* expr, const char* what)
{
    if (expr->tag != e_varref || expr->src.varref.type != v_float) {
        parse_error_at(expr->source_pos, "$Z must be a simple floating point variable", what);
    }
}


// Stops with an error unless 'expr' is a simple numeric variable, floating
// point or integer, as needed in FOR and NEXT. The C64 allows only floating
// point, a limit of its ROM that no program that works on it depends on
static void check_simple_counter(const ast_expr* expr, const char* what)
{
    if (expr->tag != e_varref
        || (expr->src.varref.type != v_float && expr->src.varref.type != v_integer)) {
        parse_error_at(expr->source_pos, "$Z must be a simple numeric variable", what);
    }
}


// The value of 'expr' if it is a number written in the program, possibly
// with a sign; false if it is not
static bool literal_number(const ast_expr* expr, floating* value)
{
    floating sign = 1;
    while (expr->tag == e_unary_minus || expr->tag == e_unary_plus) {
        sign = expr->tag == e_unary_minus ? -sign : sign;
        expr = expr->arguments.items[0];
    }
    if (expr->tag != e_number || !expr->known.number.got_value) {
        return false;
    }
    *value = sign * expr->known.number.value;
    return true;
}


// Whether 'value' is a whole number; one of 2^52 or more always is. Without
// floor(), so the parser needs no math library
static bool is_whole(floating value)
{
    floating size = value < 0 ? -value : value;
    return size >= 4503599627370496.0 || (floating)(int64_t)value == value;
}


// DEF FN name(parameter) = number. The parameters are the e_FN node, with the
// parameter as its argument as in a call, and the body
static ast_stmt* parse_DEF(void)
{
    ast_stmt* stmt = ast_new_stmt(s_DEF);
    next();
    if (parser.lex.tag != t_FN) {
        parse_error("FN expected after DEF");
    }
    next();
    ast_expr* fn = parse_fn_name();
    ast_expr* parameter = parse_varref();
    check_simple_float(parameter, "The parameter of a function");
    check_not_reserved(parameter, "a parameter");
    ast_add_expr(&fn->arguments, parameter);
    if (parser.lex.tag != t_paren_close) {
        parse_error_syntax();
    }
    next();
    if (parser.lex.tag != t_eq) {
        parse_error_syntax();
    }
    next();
    ast_expr* body = parse_expr();
    check_type(body, r_number);
    ast_add_expr(&stmt->param, fn);
    ast_add_expr(&stmt->param, body);
    end_of_stmt();
    return stmt;
}


// Value of an unquoted DATA item read into a numeric variable, as READ does
// on the C64: spaces are ignored everywhere, and an optional sign, digits, a
// '.' and an exponent may all be left out, so "", ".", "-" and "E5" are 0.
// Returns false if anything else is in the item, which READ rejects
static bool data_number(char_range text, ast_known_number* value)
{
    cbuf_clear(&parser.parse.scratch);
    for (size_t i = 0; i < text.len; ++i) {
        char ch = text.str[i];
        if (ch != ' ' && ch != '\t') {
            cbuf_putc(&parser.parse.scratch, ch);
        }
    }

    const char* str = cbuf_getz(&parser.parse.scratch);
    const char* pos = skip_floating(str);
    if (*pos != '\0') {
        return false;
    }

    // strtod() converts nothing in eg. "-" or "E5", which leaves 0
    floating number = strtod(str, NULL);
    if (number == HUGE_VAL || number == -HUGE_VAL) {
        return false;   // Too big: READ fails as for any other bad item
    }
    set_number(value, number == 0.0 ? 0.0 : number);     // Not -0
    return true;
}


// DATA with a list of items, which may be empty. The lexer gives the items
// as t_data_quoted and t_data_unquoted, with spaces before them skipped.
// READ on the C64 only finds DATA at the start of a line or after ':', so
// DATA right after THEN is never read; it becomes s_nop with a warning
static ast_stmt* parse_DATA(bool after_then)
{
    size_t pos = source_pos();
    ast_stmt* stmt = ast_new_stmt(s_DATA);
    next();
    for (;;) {
        ast_data_item* item = ast_add_data_item(&stmt->src.data);
        switch (parser.lex.tag) {
            case t_data_quoted:
                // Never a number, as READ on the C64 rejects "5" for a number
                item->text = unquote(parser.lex.text);
                break;
            case t_data_unquoted:
                item->text = parser.lex.text;
                item->is_number = data_number(item->text, &item->number);
                break;
            default:
                assert(false);
                break;
        }
        item->codes = count_codes(item->text);
        next();
        if (parser.lex.tag != t_comma) {
            break;
        }
        next();
    }
    if (parser.lex.tag != t_colon && parser.lex.tag != t_eol) {
        // Eg. DATA "AB"CD, where READ stops with a syntax error on the C64
        parse_error("',' or the end of the statement expected after a quoted DATA item");
    }
    if (after_then) {
        parse_warning_at(pos, "DATA right after THEN is never read, as on the C64");
        return ast_new_stmt(s_nop);
    }
    return stmt;
}


// DIM with a list of variables. As on the C64, a simple variable is allowed
static ast_stmt* parse_DIM(void)
{
    ast_stmt* stmt = ast_new_stmt(s_DIM);
    next();
    parse_varref_list(stmt, false);
    end_of_stmt();
    return stmt;
}


// FOR variable = from TO to [STEP step]. Without STEP there are 3 parameters
static ast_stmt* parse_FOR(void)
{
    ast_stmt* stmt = ast_new_stmt(s_FOR);
    next();
    ast_expr* variable = parse_varref();
    check_simple_counter(variable, "The variable of FOR");
    check_not_reserved(variable, "the variable of FOR");
    ast_add_expr(&stmt->param, variable);
    if (parser.lex.tag != t_eq) {
        parse_error_syntax();
    }
    next();
    ast_expr* from = parse_expr();
    check_type(from, r_number);
    ast_add_expr(&stmt->param, from);
    if (parser.lex.tag != t_TO) {
        parse_error("TO expected");
    }
    next();
    ast_expr* to = parse_expr();
    check_type(to, r_number);
    ast_add_expr(&stmt->param, to);
    if (parser.lex.tag == t_STEP) {
        next();
        ast_expr* step = parse_expr();
        check_type(step, r_number);
        ast_add_expr(&stmt->param, step);
        // NEXT stores the variable plus the step as LET does, rounded down,
        // so with STEP 0.5 an integer never moves, and STEP 1.5 is STEP 1
        floating value;
        if (variable->src.varref.type == v_integer && literal_number(step, &value)
            && !is_whole(value)) {
            parse_warning_at(step->source_pos, "STEP is not a whole number, but the variable "
                             "is an integer, so it is rounded down after each step");
        }
    }
    end_of_stmt();
    return stmt;
}


// GET with a list of variables, or GET# file, variables with the file number
// as the first parameter
static ast_stmt* parse_GET(void)
{
    next();
    if (parser.lex.tag != t_hash) {
        ast_stmt* stmt = ast_new_stmt(s_GET);
        parse_varref_list(stmt, true);
        end_of_stmt();
        return stmt;
    }
    ast_stmt* stmt = ast_new_stmt(s_GET_hash);
    next();
    ast_expr* file = parse_expr();
    check_type(file, r_number);
    ast_add_expr(&stmt->param, file);
    if (parser.lex.tag != t_comma) {
        parse_error_syntax();
    }
    next();
    parse_varref_list(stmt, true);
    end_of_stmt();
    return stmt;
}


// INPUT with an optional prompt and a list of variables. As on the C64, the
// prompt can only be a string literal, followed by ';'. The prompt is the
// first parameter, as e_string, so it cannot be mistaken for a variable
static ast_stmt* parse_INPUT(void)
{
    ast_stmt* stmt = ast_new_stmt(s_INPUT);
    next();
    if (parser.lex.tag == t_literal_str) {
        size_t pos = source_pos();
        ast_expr* prompt = parse_literal_str();
        prompt->source_pos = pos;
        ast_add_expr(&stmt->param, prompt);
        if (parser.lex.tag != t_semi) {
            parse_error("';' expected after the prompt of INPUT");
        }
        next();
    }
    parse_varref_list(stmt, true);
    end_of_stmt();
    return stmt;
}


// INPUT# file, variables. As on the C64, "INPUT #" with a space is not this,
// but INPUT followed by '#', which is an error
static ast_stmt* parse_INPUT_hash(void)
{
    ast_stmt* stmt = ast_new_stmt(s_INPUT_hash);
    next();
    ast_expr* file = parse_expr();
    check_type(file, r_number);
    ast_add_expr(&stmt->param, file);
    if (parser.lex.tag != t_comma) {
        parse_error_syntax();
    }
    next();
    parse_varref_list(stmt, true);
    end_of_stmt();
    return stmt;
}


// TAB(number) or SPC(number) in the list of PRINT. The '(' is part of the
// keyword, so "TAB (5)" is the array TA, as on the C64
static ast_expr* parse_tab_spc(expr_tag tag)
{
    size_t pos = source_pos();
    next();
    ast_expr* argument = parse_expr();
    check_type(argument, r_number);
    if (parser.lex.tag != t_paren_close) {
        parse_error_syntax();
    }
    next();
    return new_unary(tag, r_undefined, pos, argument);
}


// Adds the list of PRINT or CMD to 'param', up to the end of the statement:
// expressions, e_semicolon, e_comma, e_TAB and e_SPC in the order written.
// Expressions may follow each other without a separator, which the C64
// prints as if ';' were between them
static void parse_print_list(ast_expr_array* param)
{
    for (;;) {
        token_tag tag = parser.lex.tag;
        if (tag == t_colon || tag == t_eol) {
            return;
        }
        ast_expr* item = NULL;
        switch (tag) {
            case t_semi:
            case t_comma:
                item = ast_new_expr(tag == t_semi ? e_semicolon : e_comma, r_undefined);
                item->source_pos = source_pos();
                next();
                break;
            case t_TAB_paren_open:
                item = parse_tab_spc(e_TAB);
                break;
            case t_SPC_paren_open:
                item = parse_tab_spc(e_SPC);
                break;
            default:
                // A token that cannot begin an expression is a syntax error
                // there, at the same position
                item = parse_expr();
                break;
        }
        ast_add_expr(param, item);
    }
}


// PRINT with its list, which may be empty
static ast_stmt* parse_PRINT(void)
{
    ast_stmt* stmt = ast_new_stmt(s_PRINT);
    next();
    parse_print_list(&stmt->param);
    return stmt;
}


// PRINT# file and CMD file, optionally followed by ',' and a list as for
// PRINT. As on the C64, "PRINT #" with a space is PRINT followed by '#',
// which is an error
static ast_stmt* parse_file_print(stmt_tag tag)
{
    ast_stmt* stmt = ast_new_stmt(tag);
    next();
    ast_expr* file = parse_expr();
    check_type(file, r_number);
    ast_add_expr(&stmt->param, file);
    if (parser.lex.tag == t_comma) {
        next();
        parse_print_list(&stmt->param);
    }
    end_of_stmt();
    return stmt;
}


// SYS address. On the C64, the machine code may read more from the line
// itself, eg. SYS 49152,1,2, and BASIC goes on where it stops. That is not
// supported: the rest of the statement is skipped with a warning
static ast_stmt* parse_SYS(void)
{
    ast_stmt* stmt = ast_new_stmt(s_SYS);
    next();
    ast_expr* address = parse_expr();
    check_type(address, r_number);
    ast_add_expr(&stmt->param, address);
    if (parser.lex.tag != t_colon && parser.lex.tag != t_eol) {
        parse_warning_at(source_pos(),
            "Parameters for machine code after the address of SYS are not supported; ignored");
        while (parser.lex.tag != t_colon && parser.lex.tag != t_eol) {
            next();
        }
    }
    return stmt;
}


// NEXT with an optional list of variables: NEXT, NEXT I or NEXT J,I
static ast_stmt* parse_NEXT(void)
{
    ast_stmt* stmt = ast_new_stmt(s_NEXT);
    next();
    if (parser.lex.tag != t_colon && parser.lex.tag != t_eol) {
        parse_varref_list(stmt, false);
        for (size_t i = 0; i < stmt->param.count; ++i) {
            check_simple_counter(stmt->param.items[i], "The variable of NEXT");
        }
    }
    end_of_stmt();
    return stmt;
}


// READ with a list of variables
static ast_stmt* parse_READ(void)
{
    ast_stmt* stmt = ast_new_stmt(s_READ);
    next();
    parse_varref_list(stmt, true);
    end_of_stmt();
    return stmt;
}


// Line number that a jump goes to. As on the C64, a missing line number is
// line 0, with a warning
static ast_expr* parse_jump_target(void)
{
    size_t pos = source_pos();
    ast_expr* expr;
    if (parser.lex.tag == t_line_number) {
        expr = ast_new_lineno(parse_lineno());
    } else {
        parse_warning_at(pos, "No line number, so it goes to line 0, as on the C64");
        expr = ast_new_lineno(0);
    }
    expr->source_pos = pos;
    return expr;
}


// The C64 ignores the rest of the statement after the line number of GOTO
// and GOSUB: GOTO jumps, and RETURN goes on after the statement. Skip it with
// a warning
static void skip_rest_of_jump(void)
{
    if (parser.lex.tag != t_colon && parser.lex.tag != t_eol) {
        parse_warning_at(source_pos(), "The rest of the statement is ignored, as on the C64");
        while (parser.lex.tag != t_colon && parser.lex.tag != t_eol) {
            next();
        }
    }
}


// GOTO or GOSUB with its line number, after the keyword
static ast_stmt* parse_jump(stmt_tag tag)
{
    ast_stmt* stmt = ast_new_stmt(tag);
    stmt->source_pos = source_pos();
    ast_add_expr(&stmt->param, parse_jump_target());
    skip_rest_of_jump();
    return stmt;
}


// GOTO line or GOSUB line
static ast_stmt* parse_GOTO_GOSUB(stmt_tag tag)
{
    next();
    return parse_jump(tag);
}


// GO TO line, the same as GOTO. There is no GO SUB
static ast_stmt* parse_GO(void)
{
    next();
    if (parser.lex.tag != t_TO) {
        parse_error("TO expected after GO");
    }
    next();
    return parse_jump(s_GOTO);
}


// ON number GOTO lines, or ON number GOSUB lines. As on the C64, an empty
// line number is line 0. Unlike GOTO, anything after the line numbers is an
// error, as it is on the C64 when the number is not among them
static ast_stmt* parse_ON(void)
{
    next();
    ast_expr* number = parse_expr();
    check_type(number, r_number);
    ast_stmt* stmt = NULL;
    switch (parser.lex.tag) {
        case t_GOTO : stmt = ast_new_stmt(s_ON_GOTO); break;
        case t_GOSUB: stmt = ast_new_stmt(s_ON_GOSUB); break;
        default     : parse_error("GOTO or GOSUB expected"); break;
    }
    next();
    ast_add_expr(&stmt->param, number);
    for (;;) {
        ast_add_expr(&stmt->param, parse_jump_target());
        if (parser.lex.tag != t_comma) {
            break;
        }
        next();
    }
    end_of_stmt();
    return stmt;
}


static void parse_all_stmts(ast_stmt_list* list, bool after_then);


// IF condition THEN line, IF condition GOTO line, or IF condition THEN
// statements. The body is the rest of the line, which is skipped when the
// condition is false, so a jump to a line becomes GOTO first in the body. As
// on the C64, the condition may be a string, which is true if not empty
static ast_stmt* parse_IF(void)
{
    ast_stmt* stmt = ast_new_stmt(s_IF);
    next();
    ast_add_expr(&stmt->param, parse_expr());
    bool after_then = false;
    switch (parser.lex.tag) {
        case t_THEN:
            next();
            if (parser.lex.tag == t_line_number) {
                ast_add_stmt(&stmt->src.body, parse_jump(s_GOTO));
            } else {
                after_then = true;
            }
            break;
        case t_GOTO:
            next();
            ast_add_stmt(&stmt->src.body, parse_jump(s_GOTO));
            break;
        default:
            parse_error("THEN or GOTO expected");
            break;
    }
    parse_all_stmts(&stmt->src.body, after_then);
    return stmt;
}


// Parses all statements to the end of the line into 'list'. If 'after_then',
// the first statement comes right after THEN, which matters for DATA
static void parse_all_stmts(ast_stmt_list* list, bool after_then)
{
    for (bool first = true; parser.lex.tag != t_eol; first = false) {
        ast_stmt* stmt = NULL;
        size_t pos = source_pos();
        switch (parser.lex.tag) {
            case t_identifier:
                stmt = parse_assignment();
                break;
            case t_colon:
                next();
                break;
            case t_CLOSE:
                stmt = parse_typed_stmt(s_CLOSE);
                break;
            case t_CLR:
                stmt = parse_simple(s_CLR);
                break;
            case t_CMD:
                stmt = parse_file_print(s_CMD);
                break;
            case t_CONT:
                if (parser.parse.line->lineno != NO_LINE_NUMBER) {
                    parse_warning_at(source_pos(), "CONT in a program goes on with CONT "
                                     "itself, so the program never ends, as on the C64");
                }
                stmt = parse_simple(s_CONT);
                break;
            case t_DATA:
                stmt = parse_DATA(first && after_then);
                break;
            case t_DEF:
                stmt = parse_DEF();
                break;
            case t_DIM:
                stmt = parse_DIM();
                break;
            case t_END:
                stmt = parse_simple(s_END);
                break;
            case t_FOR:
                stmt = parse_FOR();
                break;
            case t_GET:
                stmt = parse_GET();
                break;
            case t_GO:
                stmt = parse_GO();
                break;
            case t_GOSUB:
                stmt = parse_GOTO_GOSUB(s_GOSUB);
                break;
            case t_GOTO:
                stmt = parse_GOTO_GOSUB(s_GOTO);
                break;
            case t_IF:
                stmt = parse_IF();
                break;
            case t_INPUT:
                stmt = parse_INPUT();
                break;
            case t_INPUT_hash:
                stmt = parse_INPUT_hash();
                break;
            case t_LET:
                stmt = parse_LET();
                break;
            case t_LIST:
                stmt = parse_LIST();
                break;
            case t_LOAD:
                stmt = parse_typed_stmt(s_LOAD);
                break;
            case t_NEW:
                stmt = parse_simple(s_NEW);
                break;
            case t_NEXT:
                stmt = parse_NEXT();
                break;
            case t_ON:
                stmt = parse_ON();
                break;
            case t_OPEN:
                stmt = parse_typed_stmt(s_OPEN);
                break;
            case t_POKE:
                stmt = parse_typed_stmt(s_POKE);
                break;
            case t_PRINT:
                stmt = parse_PRINT();
                break;
            case t_PRINT_hash:
                stmt = parse_file_print(s_PRINT_hash);
                break;
            case t_READ:
                stmt = parse_READ();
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
            case t_SAVE:
                stmt = parse_typed_stmt(s_SAVE);
                break;
            case t_STOP:
                stmt = parse_simple(s_STOP);
                break;
            case t_SYS:
                stmt = parse_SYS();
                break;
            case t_SYSTEM:
                stmt = parse_typed_stmt(s_SYSTEM);
                break;
            case t_VERIFY:
                stmt = parse_typed_stmt(s_VERIFY);
                break;
            case t_WAIT:
                stmt = parse_typed_stmt(s_WAIT);
                break;
            default:
                parse_error_syntax();
                return;
        }
        if (stmt) {
            stmt->source_pos = pos;
        }
        ast_add_stmt(list, stmt);
    }
}


// Parse line. The tree is allocated from 'region', or from the line's own
// region if NULL. If parsing stops with an error, parser_recover() frees the
// line
// Put the token in 'parser.lex' to 'out' as LIST shows it
static void list_token(char_buffer* out)
{
    token_tag tag = parser.lex.tag;
    char_range text = parser.lex.text;
    if (tag >= t_ABS) {
        cbuf_putz(out, token_name(tag));
    } else if (tag == t_pi) {
        cbuf_putz(out, "\xCF\x80");     // pi in UTF-8
    } else if (tag == t_identifier || tag == t_literal_int || tag == t_literal_float
               || tag == t_line_number) {
        for (size_t i = 0; i < text.len; ++i) {
            cbuf_putc(out, to_upper(text.str[i]));
        }
    } else {
        cbuf_putr(out, text);
    }
}


// The text of 'line' as LIST shows it, see ast_line.listing. Lexing it once
// more finds no errors, as the line has been parsed. What is between tokens,
// such as spaces and the text after REM, is kept, but not the spaces after
// the line number or at the end, which the C64 never stores either
static const char* make_listing(const ast_line* line)
{
    char_buffer* out = &parser.parse.scratch;
    cbuf_clear(out);
    lex_start(line->source);
    lex_next();
    if (parser.lex.tag == t_line_number) {
        lex_next();
    }
    const char* gap = parser.lex.text.str;
    while (parser.lex.tag != t_eol) {
        cbuf_putn(out, gap, (size_t)(parser.lex.text.str - gap));
        list_token(out);
        gap = parser.lex.text.str + parser.lex.text.len;
        lex_next();
    }
    cbuf_putn(out, gap, (size_t)(parser.lex.text.str - gap));
    char_range text = cbuf_getr(out);
    while (text.len > 0 && text.str[text.len - 1] == ' ') {
        --text.len;
    }
    return region_copy_r(line->region, text);
}


ast_line* parse_line(const char* source, mem_region* region)
{
    assert(!parser.parse.line);     // Parsing a line already, or not recovered
    parser.parse.line = ast_new_line(region, source);
    ast_begin_line(parser.parse.line);
    lex_start(parser.parse.line->source);
    next();
    parser.parse.line->lineno = parse_optional_lineno();
    // A line with something after the line number, but no statements, such as
    // only REM, gets s_nop; a line number alone deletes the line on the C64
    bool has_content = parser.lex.tag != t_eol;
    parse_all_stmts(&parser.parse.line->stmts, false);
    if (has_content && parser.parse.line->stmts.count == 0) {
        ast_add_stmt(&parser.parse.line->stmts, ast_new_stmt(s_nop));
    }
    parser.parse.line->listing = make_listing(parser.parse.line);
#ifdef DEBUG
    // Debug builds check every line the parser builds
    ast_check_line(parser.parse.line);
#endif
    ast_end_line();
    ast_line* line = parser.parse.line;
    parser.parse.line = NULL;
    return line;
}


// Parse all lines of 'text' into ast.current
void parse_lines(const char* text, mem_region* region)
{
    assert(!parser.parse.prog_text);
    parser.parse.prog_text = true;
    const char* pos = text;
    size_t text_line = 0;
    while (*pos) {
        ast_line* line = parse_line(pos, region);
        line->text_line = ++text_line;
        if (line->lineno == NO_LINE_NUMBER && line->stmts.count == 0) {
            ast_free_line(line);
        } else {
            ast_prog_append(line);
        }
        pos = skip_to_eol(pos);
        if (*pos == '\r') {
            ++pos;
            if (*pos == '\n') {
                ++pos;
            }
        } else if (*pos == '\n') {
            ++pos;
        }
    }
    parser.parse.prog_text = false;
}


// Load and parse a program, which becomes ast.current. If parsing stops with
// an error, parser_recover() frees it
ast_prog* parse_prog(const file_spec* spec, char_range dir, mem_region* region)
{
    // The caller keeps or frees the program it had, as it would be lost here
    assert(ast.current == NULL);
    assert(!parser.parse.prog);     // Loading a program already, or not recovered

    // NOTE: each program is parsed once: the compiler looks a program up by
    //       the path of its file before it parses it (load_target())

    // A global buffer is used, so it is not lost when an error goes on at
    // common.on_error while it is in use
    char_buffer* text = &parser.parse.text;
    cbuf_clear(text);
    const char* path;
    if (!prog_load(text, spec, dir, &path)) {
        return NULL;
    }
    ast_prog* prog = ast_new_prog(ustr_get_r(spec->name), ustr_get_z(path));
    ast.current = prog;
    parser.parse.prog = prog;
    // Only one program is parsed at a time, so it is not set back afterwards
    parser.parse.file = prog->open_path->text.str;
    parse_lines(cbuf_getz(text), region);
    parser.parse.prog = NULL;
    return prog;
}


bool parse_is_name(const char* text)
{
    // In capitals, as keywords are found in them
    char_buffer name;
    cbuf_init(&name, 0);
    bool ok = is_alpha(*text);
    for (const char* p = text; *p && ok; ++p) {
        ok = is_alpha(*p) || is_digit(*p);
        cbuf_putc(&name, to_upper(*p));
    }
    if (ok) {
        lex_start(cbuf_getz(&name));
        lex_next();
        ok = parser.lex.tag == t_identifier
             && equals_rz(cbuf_getr(&parser.lex.no_spaces), cbuf_getz(&name));
        lex_next();
        ok = ok && parser.lex.tag == t_eol;
    }
    cbuf_free(&name);
    return ok;
}
