#include <ast/info.h>
#include <ast/types.h>
#include <runtime.h>
#include <assert.h>
#include <stddef.h>


// All statements, indexed by tag. Each function that uses the table checks
// that it has one row per tag
static const ast_stmt_info stmt_info[] = {
    { s_undefined,  "(undefined)", NULL },
    { s_fatal,      "fatal",    "" },
    { s_nop,        "nop",      "" },
    { s_CLOSE,      "CLOSE",    "N" },
    { s_CLR,        "CLR",      "" },
    { s_CMD,        "CMD",      "NP*" },
    { s_CONT,       "CONT",     "" },
    { s_DEF,        "DEF",      "DN" },
    { s_DATA,       "DATA",     "" },       // The items are in src.data
    { s_DIM,        "DIM",      "VV*" },
    { s_END,        "END",      "" },
    { s_FOR,        "FOR",      "CNN|N" },
    { s_GET,        "GET",      "VV*" },
    { s_GET_hash,   "GET#",     "NVV*" },
    { s_GOSUB,      "GOSUB",    "L" },
    { s_GOTO,       "GOTO",     "L" },
    { s_IF,         "IF",       "?" },      // The body is in src.body
    { s_INPUT,      "INPUT",    "QVV*/VV*" },
    { s_INPUT_hash, "INPUT#",   "NVV*" },
    { s_LET,        "LET",      "V=" },
    { s_LIST,       "LIST",     "LL" },
    { s_LOAD,       "LOAD",     "|SNN" },
    { s_NEW,        "NEW",      "" },
    { s_NEXT,       "NEXT",     "C*" },
    { s_ON_GOSUB,   "ON_GOSUB", "NLL*" },
    { s_ON_GOTO,    "ON_GOTO",  "NLL*" },
    { s_OPEN,       "OPEN",     "N|NNS" },
    { s_POKE,       "POKE",     "NN" },
    { s_PRINT,      "PRINT",    "P*" },
    { s_PRINT_hash, "PRINT#",   "NP*" },
    { s_READ,       "READ",     "VV*" },
    { s_RESTORE,    "RESTORE",  "" },
    { s_RETURN,     "RETURN",   "" },
    { s_RUN,        "RUN",      "|L" },
    { s_SAVE,       "SAVE",     "|SNN" },
    { s_STOP,       "STOP",     "" },
    { s_SYS,        "SYS",      "N" },
    { s_SYSTEM,     "SYSTEM",   "S" },
    { s_VERIFY,     "VERIFY",   "|SNN" },
    { s_WAIT,       "WAIT",     "NN|N" },
};


// All expressions, indexed by tag, checked as the statements are
static const ast_expr_info expr_info[] = {
    { e_undefined,      "(undefined)",  '-', NULL },
    { e_lineno,         "lineno",       'L', "" },
    { e_varref,         "varref",       '*', "N*" },    // Indices only for arrays
    { e_number,         "number",       'N', "" },
    { e_string,         "string",       'S', "" },
    { e_unary_plus,     "unary_plus",   '*', "?" },
    { e_unary_minus,    "unary_minus",  'N', "N" },
    { e_NOT,            "NOT",          'N', "N" },
    { e_power,          "power",        'N', "NN" },
    { e_mul,            "mul",          'N', "NN" },
    { e_div,            "div",          'N', "NN" },
    { e_add,            "add",          'N', "NN" },
    { e_concat,         "concat",       'S', "SS" },
    { e_sub,            "sub",          'N', "NN" },
    { e_eq,             "eq",           'N', "?=" },
    { e_ne,             "ne",           'N', "?=" },
    { e_lt,             "lt",           'N', "?=" },
    { e_le,             "le",           'N', "?=" },
    { e_gt,             "gt",           'N', "?=" },
    { e_ge,             "ge",           'N', "?=" },
    { e_always_true,    "always_true",  'N', "?=" },
    { e_AND,            "AND",          'N', "NN" },
    { e_OR,             "OR",           'N', "NN" },
    { e_FN,             "FN",           'N', "N" },
    { e_semicolon,      "semicolon",    '-', "" },
    { e_comma,          "comma",        '-', "" },
    { e_TAB,            "TAB",          '-', "N" },
    { e_SPC,            "SPC",          '-', "N" },
    { e_ABS,            "ABS",          'N', "N" },
    { e_ASC,            "ASC",          'N', "S" },
    { e_ATN,            "ATN",          'N', "N" },
    { e_CHR_dollar,     "CHR$",         'S', "N" },
    { e_COS,            "COS",          'N', "N" },
    { e_ENV_dollar,     "ENV$",         'S', "S" },
    { e_EXP,            "EXP",          'N', "N" },
    { e_FRE,            "FRE",          'N', "?" },
    { e_INT,            "INT",          'N', "N" },
    { e_LEFT_dollar,    "LEFT$",        'S', "SN" },
    { e_LEN,            "LEN",          'N', "S" },
    { e_LOG,            "LOG",          'N', "N" },
    { e_MID_dollar,     "MID$",         'S', "SN|N" },
    { e_PEEK,           "PEEK",         'N', "N" },
    { e_POS,            "POS",          'N', "?" },
    { e_RIGHT_dollar,   "RIGHT$",       'S', "SN" },
    { e_RND,            "RND",          'N', "N" },
    { e_SGN,            "SGN",          'N', "N" },
    { e_SIN,            "SIN",          'N', "N" },
    { e_SQR,            "SQR",          'N', "N" },
    { e_STR_dollar,     "STR$",         'S', "N" },
    { e_TAN,            "TAN",          'N', "N" },
    { e_USR,            "USR",          'N', "N" },
    { e_VAL,            "VAL",          'N', "S" },
    { e_TI,             "TI",           'N', "" },
    { e_TI_dollar,      "TI$",          'S', "" },
    { e_ST,             "ST",           'N', "" },
    { e_test,           "test",         'N', "" },
};


// The description of a statement tag, NULL if not valid in a tree
const ast_stmt_info* ast_stmt_info_of(stmt_tag tag)
{
    assert(elements(stmt_info) == s_end_of_values);
    if (tag == s_undefined || (size_t)tag >= elements(stmt_info)) {
        return NULL;
    }
    return &stmt_info[tag];
}


// The description of an expression tag, NULL if not valid in a tree
const ast_expr_info* ast_expr_info_of(expr_tag tag)
{
    assert(elements(expr_info) == e_end_of_values);
    if (tag == e_undefined || (size_t)tag >= elements(expr_info)) {
        return NULL;
    }
    return &expr_info[tag];
}


// The name of a statement tag
const char* ast_stmt_name(stmt_tag tag)
{
    if ((size_t)tag >= elements(stmt_info)) {
        return "(bad)";
    }
    return stmt_info[tag].name;
}


// The name of an expression tag
const char* ast_expr_name(expr_tag tag)
{
    if ((size_t)tag >= elements(expr_info)) {
        return "(bad)";
    }
    return expr_info[tag].name;
}


// Whether a variable of type 'type' is an array
bool ast_is_array(varref_type type)
{
    return type == v_float_array || type == v_integer_array || type == v_string_array;
}


// The suffix of the name of a variable of type 'type'
const char* ast_type_suffix(varref_type type)
{
    switch (type) {
        case v_integer:
        case v_integer_array:
            return "%";
        case v_string:
        case v_string_array:
            return "$";
        default:
            return "";
    }
}
