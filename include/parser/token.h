#ifndef PARSER_TOKEN_H
#define PARSER_TOKEN_H

// Outside the parser module, <parser.h> is included instead of this header
#if !defined(PARSER_MODULE) && !defined(PARSER_H)
    #error "Outside the parser module, include <parser.h>, not <parser/...>"
#endif

#include <stddef.h>


// Type of token
typedef enum {
    t_bol = 0,
    t_bad,
    t_eol,
    t_paren_open,
    t_paren_close,
    t_plus,
    t_minus,
    t_mul,
    t_div,
    t_comma,
    t_dollar,
    t_colon,
    t_semi,
    t_hash,
    t_caret,
    t_eq,
    t_lt,
    t_gt,
    t_percent,
    t_pi,
    t_literal_int,
    t_literal_str,
    t_literal_float,
    t_line_number,
    t_identifier,
    t_data_quoted,
    t_data_unquoted,
    t_ABS,
    t_AND,
    t_ASC,
    t_ATN,
    t_CHR_dollar,
    t_CLOSE,
    t_CLR,
    t_CMD,
    t_CONT,
    t_COS,
    t_DATA,
    t_DEF,
    t_DIM,
    t_END,
    t_ENV_dollar,
    t_EXP,
    t_FN,
    t_FOR,
    t_FRE,
    t_GET,
    t_GOSUB,
    t_GOTO,
    t_GO,
    t_IF,
    t_INPUT_hash,
    t_INPUT,
    t_INT,
    t_LEFT_dollar,
    t_LEN,
    t_LET,
    t_LIST,
    t_LOAD,
    t_LOG,
    t_MID_dollar,
    t_NEW,
    t_NEXT,
    t_NOT,
    t_ON,
    t_OPEN,
    t_OR,
    t_PEEK,
    t_POKE,
    t_POS,
    t_PRINT,
    t_PRINT_hash,
    t_READ,
    t_REM,
    t_RESTORE,
    t_RETURN,
    t_RIGHT_dollar,
    t_RND,
    t_RUN,
    t_SAVE,
    t_SGN,
    t_SIN,
    t_SPC_paren_open,
    t_SQR,
    t_STEP,
    t_STOP,
    t_STR_dollar,
    t_SYS,
    t_SYSTEM,
    t_TAB_paren_open,
    t_TAN,
    t_THEN,
    t_TO,
    t_USR,
    t_VAL,
    t_VERIFY,
    t_WAIT,
} token_tag;


// A single token
typedef struct {
    token_tag tag;
} token;


// Special keyword handling (keyword.flags)
typedef enum {
    kw_normal,
    kw_use_linget,
    kw_data,
    kw_skip_to_eol,
} kw_special;


// Keyword identified by kw_match()
typedef struct {
    token_tag   tag;
    size_t      len;
    const char* str;
    kw_special  special;
} keyword;


// For debugging
const char* token_name(token_tag tag);


// Keyword handling
void init_keywords(void);
const keyword* kw_match(const char* begin);


#endif // PARSER_TOKEN_H
