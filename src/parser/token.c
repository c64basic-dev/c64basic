#include <parser/token.h>
#include <runtime.h>
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>


// Maps 'tag' to its symbolic name
const char* token_name(token_tag tag)
{
    switch (tag) {
        case t_bol           : return "bol";
        case t_eol           : return "eol";
        case t_bad           : return "bad";
        case t_paren_open    : return "paren_open";
        case t_paren_close   : return "paren_close";
        case t_plus          : return "plus";
        case t_minus         : return "minus";
        case t_mul           : return "mul";
        case t_div           : return "div";
        case t_comma         : return "comma";
        case t_dollar        : return "dollar";
        case t_colon         : return "colon";
        case t_semi          : return "semi";
        case t_eq            : return "eq";
        case t_lt            : return "lt";
        case t_gt            : return "gt";
        case t_hash          : return "hash";
        case t_caret         : return "caret";
        case t_percent       : return "percent";
        case t_pi            : return "pi";
        case t_literal_int   : return "literal_int";
        case t_literal_float : return "literal_float";
        case t_literal_str   : return "literal_str";
        case t_line_number   : return "line_number";
        case t_identifier    : return "identifier";
        case t_data_quoted   : return "data_quoted";
        case t_data_unquoted : return "data_unquoted";
        case t_ABS           : return "ABS";
        case t_AND           : return "AND";
        case t_ASC           : return "ASC";
        case t_ATN           : return "ATN";
        case t_CHR_dollar    : return "CHR$";
        case t_CLOSE         : return "CLOSE";
        case t_CLR           : return "CLR";
        case t_CMD           : return "CMD";
        case t_CONT          : return "CONT";
        case t_COS           : return "COS";
        case t_DATA          : return "DATA";
        case t_DEF           : return "DEF";
        case t_DIM           : return "DIM";
        case t_END           : return "END";
        case t_ENV_dollar    : return "ENV$";
        case t_EXP           : return "EXP";
        case t_FN            : return "FN";
        case t_FOR           : return "FOR";
        case t_FRE           : return "FRE";
        case t_GET           : return "GET";
        case t_GOSUB         : return "GOSUB";
        case t_GOTO          : return "GOTO";
        case t_GO            : return "GO";
        case t_IF            : return "IF";
        case t_INPUT_hash    : return "INPUT#";
        case t_INPUT         : return "INPUT";
        case t_INT           : return "INT";
        case t_LEFT_dollar   : return "LEFT$";
        case t_LEN           : return "LEN";
        case t_LET           : return "LET";
        case t_LIST          : return "LIST";
        case t_LOAD          : return "LOAD";
        case t_LOG           : return "LOG";
        case t_MID_dollar    : return "MID$";
        case t_NEW           : return "NEW";
        case t_NEXT          : return "NEXT";
        case t_NOT           : return "NOT";
        case t_ON            : return "ON";
        case t_OPEN          : return "OPEN";
        case t_OR            : return "OR";
        case t_PEEK          : return "PEEK";
        case t_POKE          : return "POKE";
        case t_POS           : return "POS";
        case t_PRINT         : return "PRINT";
        case t_PRINT_hash    : return "PRINT#";
        case t_READ          : return "READ";
        case t_REM           : return "REM";
        case t_RESTORE       : return "RESTORE";
        case t_RETURN        : return "RETURN";
        case t_RIGHT_dollar  : return "RIGHT$";
        case t_RND           : return "RND";
        case t_RUN           : return "RUN";
        case t_SAVE          : return "SAVE";
        case t_SGN           : return "SGN";
        case t_SIN           : return "SIN";
        case t_SPC_paren_open: return "SPC(";
        case t_SQR           : return "SQR";
        case t_STEP          : return "STEP";
        case t_STOP          : return "STOP";
        case t_STR_dollar    : return "STR$";
        case t_SYS           : return "SYS";
        case t_SYSTEM        : return "SYSTEM";
        case t_TAB_paren_open: return "TAB(";
        case t_TAN           : return "TAN";
        case t_THEN          : return "THEN";
        case t_TO            : return "TO";
        case t_USR           : return "USR";
        case t_VAL           : return "VAL";
        case t_VERIFY        : return "VERIFY";
        case t_WAIT          : return "WAIT";
        default              : return "(noname)";
    }
}


// Table entry for keyword 'str' with token 'tag'
#define kw_entry(tag, str) { tag, sizeof(str) - 1, str, kw_normal }


// Table entry for keyword that enables 'LINGET'-mode
#define kw_entry_linget(tag, str) { tag, sizeof(str) - 1, str, kw_use_linget }


// Table entry for keyword DATA
#define kw_entry_data(tag, str) { tag, sizeof(str) - 1, str, kw_data }


// Table entry for keyword that skips to end-of-line (REM)
#define kw_entry_eol(tag, str) { tag, sizeof(str) - 1, str, kw_skip_to_eol }


// All keywords, in the order of the Commodore 64 BASIC ROM. kw_match() takes
// the first match, so the order decides, as it does when the C64 crunches a
// line: "INPUT#" must come before "INPUT", and "GO" after "GOTO" and "GOSUB".
// "GET#" is not a keyword on the C64, but "GET" followed by '#'. Our own
// keywords, SYSTEM and ENV$, are not in the ROM: SYSTEM comes before "SYS",
// which would take its beginning
static const keyword kw_table[] = {
    kw_entry(t_END,           "END"),
    kw_entry(t_FOR,           "FOR"),
    kw_entry(t_NEXT,          "NEXT"),
    kw_entry_data(t_DATA,     "DATA"),
    kw_entry(t_INPUT_hash,    "INPUT#"),
    kw_entry(t_INPUT,         "INPUT"),
    kw_entry(t_DIM,           "DIM"),
    kw_entry(t_READ,          "READ"),
    kw_entry(t_LET,           "LET"),
    kw_entry_linget(t_GOTO,   "GOTO"),
    kw_entry_linget(t_RUN,    "RUN"),
    kw_entry(t_IF,            "IF"),
    kw_entry(t_RESTORE,       "RESTORE"),
    kw_entry_linget(t_GOSUB,  "GOSUB"),
    kw_entry_linget(t_GO,     "GO"),
    kw_entry(t_RETURN,        "RETURN"),
    kw_entry_eol(t_REM,       "REM"),
    kw_entry(t_STOP,          "STOP"),
    kw_entry(t_ON,            "ON"),
    kw_entry(t_WAIT,          "WAIT"),
    kw_entry(t_LOAD,          "LOAD"),
    kw_entry(t_SAVE,          "SAVE"),
    kw_entry(t_VERIFY,        "VERIFY"),
    kw_entry(t_DEF,           "DEF"),
    kw_entry(t_POKE,          "POKE"),
    kw_entry(t_PRINT_hash,    "PRINT#"),
    kw_entry(t_PRINT,         "PRINT"),
    kw_entry(t_CONT,          "CONT"),
    kw_entry_linget(t_LIST,   "LIST"),
    kw_entry(t_CLR,           "CLR"),
    kw_entry(t_CMD,           "CMD"),
    kw_entry(t_SYSTEM,        "SYSTEM"),   // Ours
    kw_entry(t_SYS,           "SYS"),
    kw_entry(t_OPEN,          "OPEN"),
    kw_entry(t_CLOSE,         "CLOSE"),
    kw_entry(t_GET,           "GET"),
    kw_entry(t_NEW,           "NEW"),
    kw_entry(t_TAB_paren_open, "TAB("),
    kw_entry(t_TO,            "TO"),
    kw_entry(t_FN,            "FN"),
    kw_entry(t_SPC_paren_open, "SPC("),
    kw_entry(t_THEN,          "THEN"),
    kw_entry(t_NOT,           "NOT"),
    kw_entry(t_STEP,          "STEP"),
    // The ROM has + - * / ^ here; the lexer handles them as characters
    kw_entry(t_AND,           "AND"),
    kw_entry(t_OR,            "OR"),
    // The ROM has > = < here; the lexer handles them as characters
    kw_entry(t_SGN,           "SGN"),
    kw_entry(t_INT,           "INT"),
    kw_entry(t_ABS,           "ABS"),
    kw_entry(t_USR,           "USR"),
    kw_entry(t_FRE,           "FRE"),
    kw_entry(t_POS,           "POS"),
    kw_entry(t_SQR,           "SQR"),
    kw_entry(t_RND,           "RND"),
    kw_entry(t_LOG,           "LOG"),
    kw_entry(t_EXP,           "EXP"),
    kw_entry(t_COS,           "COS"),
    kw_entry(t_SIN,           "SIN"),
    kw_entry(t_TAN,           "TAN"),
    kw_entry(t_ATN,           "ATN"),
    kw_entry(t_PEEK,          "PEEK"),
    kw_entry(t_LEN,           "LEN"),
    kw_entry(t_STR_dollar,    "STR$"),
    kw_entry(t_VAL,           "VAL"),
    kw_entry(t_ASC,           "ASC"),
    kw_entry(t_CHR_dollar,    "CHR$"),
    kw_entry(t_LEFT_dollar,   "LEFT$"),
    kw_entry(t_RIGHT_dollar,  "RIGHT$"),
    kw_entry(t_MID_dollar,    "MID$"),
    kw_entry(t_ENV_dollar,    "ENV$"),     // Ours
};


// Keywords grouped by first letter, each group in the order of kw_table: the
// group for 'A' + i is kw_group[kw_start[i]] up to kw_group[kw_start[i + 1]].
// Built once by init_keywords() and only read afterwards, so they are not in
// 'parser' (see Code style in CLAUDE.md)
static const keyword* kw_group[elements(kw_table)];
static size_t         kw_start[27];


// Number of the group for keywords beginning with 'ch', or 26 if none can
static size_t kw_group_of(char ch)
{
    char upper = to_upper(ch);
    return upper >= 'A' && upper <= 'Z' ? (size_t)(upper - 'A') : 26;
}


// Does 'begin' begin with 'name', ignoring case? An empty 'name' does
static bool begins_with(const char* begin, const char* name)
{
    while (*name) {
        if (*name++ != to_upper(*begin++)) {
            return false;
        }
    }
    return true;
}


// Build kw_group and kw_start, and check that no keyword hides a later one
// that it begins: kw_match() takes the first match, so a longer keyword must
// come before a shorter one with the same beginning
void init_keywords(void)
{
    size_t count[26] = { 0 };
    for (size_t k = 0; k < elements(kw_table); ++k) {
        size_t group = kw_group_of(kw_table[k].str[0]);
        assert(group < 26);
        ++count[group];
        for (size_t later = k + 1; later < elements(kw_table); ++later) {
            assert(!begins_with(kw_table[later].str, kw_table[k].str));
        }
    }

    size_t next[26];
    kw_start[0] = 0;
    for (size_t group = 0; group < 26; ++group) {
        next[group] = kw_start[group];
        kw_start[group + 1] = kw_start[group] + count[group];
    }
    for (size_t k = 0; k < elements(kw_table); ++k) {
        size_t group = kw_group_of(kw_table[k].str[0]);
        kw_group[next[group]++] = &kw_table[k];
    }
}


// Check if 'str' begins with a keyword
const keyword* kw_match(const char* str)
{
    assert(str[0]);
    assert(kw_start[26] == elements(kw_table));     // init_keywords() was called
    size_t group = kw_group_of(str[0]);
    if (group == 26) {
        return NULL;
    }
    // The first character matches every keyword in the group
    for (size_t k = kw_start[group]; k < kw_start[group + 1]; ++k) {
        const keyword* kw = kw_group[k];
        if (begins_with(str + 1, kw->str + 1)) {
            return kw;
        }
    }
    return NULL;
}
