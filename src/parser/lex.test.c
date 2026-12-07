#include <common.h>
#include <parser/init.h>
#include <parser/lex.h>
#include <parser/token.h>
#include <runtime.h>
#include <testing.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include "test_parser.h"


// More tokens than any line in these tests has; stops a lexer that never ends
#define MAX_TOKENS 100


// Does the token have a 'no_spaces' value?
static bool has_no_spaces(token_tag tag)
{
    return tag == t_identifier || tag == t_literal_int
        || tag == t_literal_float || tag == t_line_number;
}


// Append the current token as name'text', followed by [no_spaces] when that
// differs from the text
static void put_token(char_buffer* buf)
{
    if (cbuf_len(buf) > 0) {
        cbuf_putc(buf, ' ');
    }
    cbuf_putz(buf, token_name(parser.lex.tag));
    cbuf_putc(buf, '\'');
    cbuf_putr(buf, parser.lex.text);
    cbuf_putc(buf, '\'');
    if (has_no_spaces(parser.lex.tag)) {
        const char* no_spaces = cbuf_getz(&parser.lex.no_spaces);
        if (!equals_rz(parser.lex.text, no_spaces)) {
            cbuf_putc(buf, '[');
            cbuf_putz(buf, no_spaces);
            cbuf_putc(buf, ']');
        }
    }
}


// The end of 'line': its first '\0', '\r' or '\n'
static const char* line_end(const char* line)
{
    while (*line != '\0' && *line != '\r' && *line != '\n') {
        ++line;
    }
    return line;
}


// Lex one line at 'line' and append its tokens before t_eol to 'got'. Also
// checks that t_eol is at the end of the line, has no text and is returned
// again by the next call
static void lex_line(char_buffer* got, const char* line)
{
    lex_start(line);
    size_t count = 0;
    for (;;) {
        lex_next();
        if (parser.lex.tag == t_eol) {
            break;
        }
        if (++count > MAX_TOKENS) {
            cbuf_putz(got, " (too many tokens)");
            return;
        }
        put_token(got);
    }
    if (parser.lex.pos != line_end(line)) {
        cbuf_putz(got, " (eol at the wrong place)");
    }
    if (parser.lex.text.len != 0) {
        cbuf_putz(got, " (eol with text)");
    }
    lex_next();
    if (parser.lex.tag != t_eol || parser.lex.pos != line_end(line)) {
        cbuf_putz(got, " (nothing after eol)");
    }
}


// Report a mismatch between 'expected' and 'got' for 'line'
static bool report(const char* line, const char* expected, char_buffer* got)
{
    bool ok = equals_zz(cbuf_getz(got), expected);
    if (!ok) {
        fprintf(stderr, "line:     \"%s\"\n", line);
        fprintf(stderr, "expected: %s\n", expected);
        fprintf(stderr, "got:      %s\n", cbuf_getz(got));
    }
    cbuf_free(got);
    return ok;
}


// Lex 'line' and compare the tokens before t_eol with 'expected'. Prints both
// on a mismatch
static bool lex_matches(const char* line, const char* expected)
{
    char_buffer got;
    cbuf_init(&got, 0);
    lex_line(&got, line);
    return report(line, expected, &got);
}


// Lex 'prog' line by line, as when a whole program is loaded: after each
// line, skip "\r\n", "\n" or "\r" and lex the next line from there. The lines
// are compared with 'expected', where they are separated by " / "
static bool lex_prog_matches(const char* prog, const char* expected)
{
    char_buffer got;
    cbuf_init(&got, 0);
    const char* line = prog;
    for (;;) {
        lex_line(&got, line);
        line = line_end(line);
        if (*line == '\0') {
            break;
        }
        if (line[0] == '\r' && line[1] == '\n') {
            line += 2;
        } else {
            ++line;
        }
        cbuf_putz(&got, " /");
    }
    return report(prog, expected, &got);
}


// Check that 'line' lexes to 'expected'; a failure reports the caller's line
#define lex_check(line, expected) TEST(lex_matches(line, expected))


// Check that 'prog' lexes to 'expected', as lex_check() does
#define lex_check_prog(prog, expected) \
    TEST(lex_prog_matches(prog, expected))


// Lines with no tokens
static void test_empty(void)
{
    lex_check("", "");
    lex_check("   ", "");
    lex_check("\t \t", "");
    lex_check("\n", "");
    lex_check("\r\n", "");
    lex_check("PRINT\nGOTO", "PRINT'PRINT'");
    lex_check("PRINT\rGOTO", "PRINT'PRINT'");
}


// Single characters with a token of their own
static void test_chars(void)
{
    lex_check("()+-*/,$:;#^=<>%",
              "paren_open'(' paren_close')' plus'+' minus'-' mul'*' div'/' "
              "comma',' dollar'$' colon':' semi';' hash'#' caret'^' eq'=' "
              "lt'<' gt'>' percent'%'");
    lex_check(" ( ) ", "paren_open'(' paren_close')'");
    lex_check("<>", "lt'<' gt'>'");
    lex_check("<=", "lt'<' eq'='");
    lex_check(">=", "gt'>' eq'='");
    lex_check("?", "PRINT'?'");
    lex_check("??", "PRINT'?' PRINT'?'");

    // '@' is an alternative to pi
    lex_check("?@*2", "PRINT'?' pi'@' mul'*' literal_int'2'");
}


// Characters with no meaning outside strings, REM and DATA
static void test_bad(void)
{
    lex_check("!", "bad'!'");
    lex_check("&", "bad'&'");
    lex_check("'", "bad'''");
    lex_check("[", "bad'['");
    lex_check("\\", "bad'\\'");
    lex_check("]", "bad']'");
    lex_check("_", "bad'_'");
    lex_check("`", "bad'`'");
    lex_check("{", "bad'{'");
    lex_check("|", "bad'|'");
    lex_check("}", "bad'}'");
    lex_check("~", "bad'~'");
    lex_check("\x7f", "bad'\x7f'");
    lex_check("A!B", "identifier'A' bad'!' identifier'B'");

    // A control character gives t_bad with no text, and is skipped
    lex_check("\x01", "bad''");
    lex_check("\x01" "A", "bad'' identifier'A'");
}


// Characters outside ASCII, encoded in UTF-8
static void test_utf8(void)
{
    // Pi, U+03C0
    lex_check("?\xCF\x80", "PRINT'?' pi'\xCF\x80'");
    lex_check("?2*\xCF\x80", "PRINT'?' literal_int'2' mul'*' pi'\xCF\x80'");

    // Any other character is one t_bad, however many bytes it has
    lex_check("\xC3\xA9", "bad'\xC3\xA9'");
    lex_check("A\xC3\xA9" "B", "identifier'A' bad'\xC3\xA9' identifier'B'");
    lex_check("\xE2\x82\xAC", "bad'\xE2\x82\xAC'");
    lex_check("\xF0\x9F\x98\x80", "bad'\xF0\x9F\x98\x80'");

    // A bad sequence is one t_bad: the first byte and the continuation bytes
    // after it
    lex_check("\xC3" "A", "bad'\xC3' identifier'A'");
    lex_check("\xCF", "bad'\xCF'");
    lex_check("\xC0\xAF", "bad'\xC0\xAF'");
    lex_check("\x80\x80\x80" "A", "bad'\x80\x80\x80' identifier'A'");
    lex_check("\xFF\xFE", "bad'\xFF' bad'\xFE'");

    // Strings, REM and DATA take any byte as it is
    lex_check("?\"\xCF\x80\xC3\"", "PRINT'?' literal_str'\"\xCF\x80\xC3\"'");
    lex_check("REM \xCF\x80", "REM'REM'");
    lex_check("DATA \xCF\x80,\xC3",
              "DATA'DATA' data_unquoted'\xCF\x80' comma',' data_unquoted'\xC3'");
}


// Every keyword on its own lexes to itself
static void test_keywords(void)
{
    static const char* const keywords[] = {
        "ABS", "AND", "ASC", "ATN", "CHR$", "CLOSE", "CLR", "CMD", "CONT",
        "COS", "DEF", "DIM", "END", "ENV$", "EXP", "FN", "FOR", "FRE", "GET", "GO",
        "GOSUB", "GOTO", "IF", "INPUT#", "INPUT", "INT", "LEFT$", "LEN", "LET",
        "LIST", "LOAD", "LOG", "MID$", "NEW", "NEXT", "NOT", "ON", "OPEN", "OR",
        "PEEK", "POKE", "POS", "PRINT#", "PRINT", "READ", "REM", "RESTORE",
        "RETURN", "RIGHT$", "RND", "RUN", "SAVE", "SGN", "SIN", "SPC(", "SQR",
        "STEP", "STOP", "STR$", "SYS", "SYSTEM", "TAB(", "TAN", "THEN", "TO", "USR",
        "VAL", "VERIFY", "WAIT",
    };
    for (size_t i = 0; i < elements(keywords); ++i) {
        char expected[40];
        snprintf(expected, sizeof expected, "%s'%s'", keywords[i], keywords[i]);
        TEST(lex_matches(keywords[i], expected));
    }

    // DATA alone has one empty item
    lex_check("DATA", "DATA'DATA' data_unquoted''");

    // Any case
    lex_check("print", "PRINT'print'");
    lex_check("PrInT", "PRINT'PrInT'");
    lex_check("chr$(65)", "CHR$'chr$' paren_open'(' literal_int'65' paren_close')'");

    // A longer keyword wins over a shorter one with the same beginning
    lex_check("INPUT#1", "INPUT#'INPUT#' literal_int'1'");
    lex_check("SYSTEM\"X\"", "SYSTEM'SYSTEM' literal_str'\"X\"'");
    lex_check("SYSTE", "SYS'SYS' identifier'TE'");
    lex_check("ENV(", "identifier'ENV' paren_open'('");
    lex_check("INPUT #1", "INPUT'INPUT' hash'#' literal_int'1'");
    lex_check("PRINT#1", "PRINT#'PRINT#' literal_int'1'");
    lex_check("PRINT #1", "PRINT'PRINT' hash'#' literal_int'1'");
    lex_check("GOSUB", "GOSUB'GOSUB'");

    // GET# is GET followed by '#', as on the C64
    lex_check("GET#1", "GET'GET' hash'#' literal_int'1'");

    // TAB( and SPC( include the parenthesis; without it they are names
    lex_check("TAB(5)", "TAB('TAB(' literal_int'5' paren_close')'");
    lex_check("SPC(5)", "SPC('SPC(' literal_int'5' paren_close')'");
    lex_check("TAB (5)", "identifier'TAB' paren_open'(' literal_int'5' paren_close')'");

    // No spaces are allowed inside a keyword
    lex_check("PR INT", "identifier'PR' INT'INT'");
}


// Keywords are found anywhere, also inside names, as when the C64 crunches a
// line
static void test_crunch(void)
{
    lex_check("FORI=1TO10",
              "FOR'FOR' identifier'I' eq'=' literal_int'1' TO'TO' literal_int'10'");
    lex_check("SCORE", "identifier'SC' OR'OR' identifier'E'");
    lex_check("TOTAL", "TO'TO' identifier'TAL'");
    lex_check("NOTE", "NOT'NOT' identifier'E'");
    lex_check("ANDY", "AND'AND' identifier'Y'");
    lex_check("LETTER", "LET'LET' identifier'TER'");
    lex_check("PREMIUM=5", "identifier'P' REM'REM'");
    lex_check("UPDATA 1,2",
              "identifier'UP' DATA'DATA' data_unquoted'1' comma',' data_unquoted'2'");
    lex_check("ATOB", "identifier'A' TO'TO' identifier'B'");
    lex_check("A TO B", "identifier'A' TO'TO' identifier'B'");
    lex_check("IFA=BTHEN10",
              "IF'IF' identifier'A' eq'=' identifier'B' THEN'THEN' line_number'10'");
    lex_check("DEFFNA(X)=X",
              "DEF'DEF' FN'FN' identifier'A' paren_open'(' identifier'X' "
              "paren_close')' eq'=' identifier'X'");

    // Spaces inside a name are skipped, but a spaced keyword is no keyword
    lex_check("D A T A", "identifier'D A T A'[DATA]");
    lex_check("FO R", "identifier'FO R'[FOR]");

    // ST and TI are variables, not keywords
    lex_check("ST", "identifier'ST'");
    lex_check("TI$", "identifier'TI' dollar'$'");
}


// Names of variables
static void test_identifiers(void)
{
    lex_check("A", "identifier'A'");
    lex_check("a", "identifier'a'");
    lex_check("AB1", "identifier'AB1'");
    lex_check("A1B2C3", "identifier'A1B2C3'");
    lex_check("A 1", "identifier'A 1'[A1]");
    lex_check("A$", "identifier'A' dollar'$'");
    lex_check("A%", "identifier'A' percent'%'");
    lex_check("A(1)", "identifier'A' paren_open'(' literal_int'1' paren_close')'");
    lex_check("X=5", "identifier'X' eq'=' literal_int'5'");
    lex_check("A  =5", "identifier'A' eq'=' literal_int'5'");
}


// Numbers in expressions, as FIN on the C64
static void test_numbers(void)
{
    lex_check("?5", "PRINT'?' literal_int'5'");
    lex_check("?123", "PRINT'?' literal_int'123'");
    lex_check("?1.5", "PRINT'?' literal_float'1.5'");
    lex_check("?.5", "PRINT'?' literal_float'.5'");
    lex_check("?1E3", "PRINT'?' literal_float'1E3'");
    lex_check("?1e3", "PRINT'?' literal_float'1e3'");
    lex_check("?1E+3", "PRINT'?' literal_float'1E+3'");
    lex_check("?1E-3", "PRINT'?' literal_float'1E-3'");
    lex_check("?1.5E-3", "PRINT'?' literal_float'1.5E-3'");
    lex_check("?1.E2", "PRINT'?' literal_float'1.E2'");
    lex_check("?.E2", "PRINT'?' literal_float'.E2'");

    // Integer values, even if written with '.' or 'E'
    lex_check("?5.", "PRINT'?' literal_int'5.'");
    lex_check("?.", "PRINT'?' literal_int'.'");
    lex_check("?1E", "PRINT'?' literal_int'1E'");
    lex_check("?1E+", "PRINT'?' literal_int'1E+'");

    // Too large for 64 bits; the lexer does not care
    lex_check("?12345678901234567890", "PRINT'?' literal_int'12345678901234567890'");

    // Spaces are allowed anywhere inside a number
    lex_check("?1 0 0", "PRINT'?' literal_int'1 0 0'[100]");
    lex_check("?1 .5", "PRINT'?' literal_float'1 .5'[1.5]");
    lex_check("?1. 5", "PRINT'?' literal_float'1. 5'[1.5]");
    lex_check("?1 E 3", "PRINT'?' literal_float'1 E 3'[1E3]");
    lex_check("?1E- 3", "PRINT'?' literal_float'1E- 3'[1E-3]");
    lex_check("?1 2 3.4 5E- 6 7", "PRINT'?' literal_float'1 2 3.4 5E- 6 7'[123.45E-67]");

    // Spaces after a number are not part of it
    lex_check("?1 :", "PRINT'?' literal_int'1' colon':'");

    // A sign is part of the number only after 'E'
    lex_check("?1+2", "PRINT'?' literal_int'1' plus'+' literal_int'2'");
    lex_check("?1-2", "PRINT'?' literal_int'1' minus'-' literal_int'2'");
    lex_check("?-5", "PRINT'?' minus'-' literal_int'5'");
    lex_check("?1E2+3", "PRINT'?' literal_float'1E2' plus'+' literal_int'3'");

    // Where a number ends
    lex_check("?1.2.3", "PRINT'?' literal_float'1.2' literal_float'.3'");
    lex_check("?1E2.5", "PRINT'?' literal_float'1E2' literal_float'.5'");
    lex_check("?1E99X", "PRINT'?' literal_float'1E99' identifier'X'");
    lex_check("?1A", "PRINT'?' literal_int'1' identifier'A'");
    lex_check("?1EE2", "PRINT'?' literal_int'1E' identifier'E2'");
    lex_check("?1ET", "PRINT'?' literal_int'1E' identifier'T'");

    // A keyword beginning with 'E' ends the number
    lex_check("?1EXP(0)",
              "PRINT'?' literal_int'1' EXP'EXP' paren_open'(' literal_int'0' paren_close')'");
    lex_check("?1 END", "PRINT'?' literal_int'1' END'END'");
}


// Line numbers, as LINGET on the C64
static void test_line_numbers(void)
{
    // First on the line
    lex_check("10", "line_number'10'");
    lex_check("10 PRINT", "line_number'10' PRINT'PRINT'");
    lex_check("  10 PRINT", "line_number'10' PRINT'PRINT'");
    lex_check("1 0 PRINT", "line_number'1 0'[10] PRINT'PRINT'");
    lex_check("010", "line_number'010'");
    lex_check("10.5", "line_number'10' literal_float'.5'");

    // Only the first number on the line, whatever follows it
    lex_check("10 PRINT 5", "line_number'10' PRINT'PRINT' literal_int'5'");
    lex_check("10 ?5", "line_number'10' PRINT'?' literal_int'5'");
    lex_check("10 A=5", "line_number'10' identifier'A' eq'=' literal_int'5'");

    // No line number in direct mode
    lex_check("PRINT 5", "PRINT'PRINT' literal_int'5'");

    // After GOTO and GOSUB, until the end of the statement
    lex_check("GOTO 10", "GOTO'GOTO' line_number'10'");
    lex_check("GOTO10", "GOTO'GOTO' line_number'10'");
    lex_check("GOTO 1 0", "GOTO'GOTO' line_number'1 0'[10]");
    lex_check("GOSUB 100", "GOSUB'GOSUB' line_number'100'");
    lex_check("GOTO 10:PRINT 5",
              "GOTO'GOTO' line_number'10' colon':' PRINT'PRINT' literal_int'5'");
    lex_check("10 GOTO10:GOTO20",
              "line_number'10' GOTO'GOTO' line_number'10' colon':' "
              "GOTO'GOTO' line_number'20'");
    lex_check("ON X GOTO 10,20,30",
              "ON'ON' identifier'X' GOTO'GOTO' line_number'10' comma',' "
              "line_number'20' comma',' line_number'30'");
    lex_check("ON X GOSUB 10,2 0:A=1.5",
              "ON'ON' identifier'X' GOSUB'GOSUB' line_number'10' comma',' "
              "line_number'2 0'[20] colon':' identifier'A' eq'=' literal_float'1.5'");

    // A line number ends at the first character that is not a digit
    lex_check("GOTO 1.5", "GOTO'GOTO' line_number'1' literal_float'.5'");
    lex_check("GOTO 1E2", "GOTO'GOTO' line_number'1' identifier'E2'");

    // GO TO is GO followed by TO
    lex_check("GO TO 100", "GO'GO' TO'TO' line_number'100'");
    lex_check("GO 100", "GO'GO' line_number'100'");

    // After RUN and LIST
    lex_check("RUN 100", "RUN'RUN' line_number'100'");
    lex_check("LIST 10-20", "LIST'LIST' line_number'10' minus'-' line_number'20'");
    lex_check("LIST -20", "LIST'LIST' minus'-' line_number'20'");
    lex_check("LIST 10-", "LIST'LIST' line_number'10' minus'-'");

    // After THEN, when a digit follows
    lex_check("IF A THEN 100", "IF'IF' identifier'A' THEN'THEN' line_number'100'");
    lex_check("IF A=5THEN100",
              "IF'IF' identifier'A' eq'=' literal_int'5' THEN'THEN' line_number'100'");
    lex_check("IF A THEN 1 00:PRINT 5",
              "IF'IF' identifier'A' THEN'THEN' line_number'1 00'[100] colon':' "
              "PRINT'PRINT' literal_int'5'");
    lex_check("IF A THEN PRINT 5",
              "IF'IF' identifier'A' THEN'THEN' PRINT'PRINT' literal_int'5'");
    lex_check("IF A THEN ?5", "IF'IF' identifier'A' THEN'THEN' PRINT'?' literal_int'5'");
    lex_check("IF A THEN.5", "IF'IF' identifier'A' THEN'THEN' literal_float'.5'");
    lex_check("IF A GOTO 100", "IF'IF' identifier'A' GOTO'GOTO' line_number'100'");
    lex_check("IF A THEN GOTO 100",
              "IF'IF' identifier'A' THEN'THEN' GOTO'GOTO' line_number'100'");

    // TO is no reason for a line number
    lex_check("FOR I=1 TO 10 STEP 2",
              "FOR'FOR' identifier'I' eq'=' literal_int'1' TO'TO' literal_int'10' "
              "STEP'STEP' literal_int'2'");

    // A new line starts afresh
    lex_check("GOTO", "GOTO'GOTO'");
    lex_check("?5", "PRINT'?' literal_int'5'");
}


// String literals
static void test_strings(void)
{
    lex_check("?\"HELLO\"", "PRINT'?' literal_str'\"HELLO\"'");
    lex_check("?\"\"", "PRINT'?' literal_str'\"\"'");
    lex_check("?\"  SPACES  \"", "PRINT'?' literal_str'\"  SPACES  \"'");
    lex_check("?\"A\";\"B\"", "PRINT'?' literal_str'\"A\"' semi';' literal_str'\"B\"'");
    lex_check("A$=\"X\"", "identifier'A' dollar'$' eq'=' literal_str'\"X\"'");

    // Contents are not lexed
    lex_check("?\"10:GOTO 20\"", "PRINT'?' literal_str'\"10:GOTO 20\"'");
    lex_check("?\"REM\"", "PRINT'?' literal_str'\"REM\"'");
    lex_check("?\"DATA 1,2\"", "PRINT'?' literal_str'\"DATA 1,2\"'");

    // "" ends one string and begins another; it is no escape
    lex_check("?\"A\"\"B\"", "PRINT'?' literal_str'\"A\"' literal_str'\"B\"'");

    // The closing quote may be left out at the end of the line
    lex_check("?\"OPEN", "PRINT'?' literal_str'\"OPEN'");
    lex_check("?\"OPEN\nPRINT", "PRINT'?' literal_str'\"OPEN'");
    lex_check("?\"", "PRINT'?' literal_str'\"'");
}


// REM and the rest of the line
static void test_rem(void)
{
    lex_check("REM", "REM'REM'");
    lex_check("REM HELLO", "REM'REM'");
    lex_check("REMARK", "REM'REM'");
    lex_check("10 REM HELLO", "line_number'10' REM'REM'");
    lex_check("A=1:REM HELLO:PRINT 5",
              "identifier'A' eq'=' literal_int'1' colon':' REM'REM'");
    lex_check("REM\"QUOTED", "REM'REM'");
    lex_check("REM HELLO\nPRINT", "REM'REM'");
    lex_check("IF X THEN REM", "IF'IF' identifier'X' THEN'THEN' REM'REM'");

    // The parser decides where REM is allowed
    lex_check("PRINT REM", "PRINT'PRINT' REM'REM'");
}


// DATA items, until ':' or the end of the line
static void test_data(void)
{
    lex_check("DATA 1,2,3",
              "DATA'DATA' data_unquoted'1' comma',' data_unquoted'2' comma',' "
              "data_unquoted'3'");
    lex_check("data 1", "DATA'data' data_unquoted'1'");
    lex_check("10 DATA 1", "line_number'10' DATA'DATA' data_unquoted'1'");
    lex_check("DATA 1.5E3,-2", "DATA'DATA' data_unquoted'1.5E3' comma',' data_unquoted'-2'");

    // Keywords are not recognized
    lex_check("DATA PRINT,TO,GOTO",
              "DATA'DATA' data_unquoted'PRINT' comma',' data_unquoted'TO' comma',' "
              "data_unquoted'GOTO'");
    lex_check("DATA 1,2 REM X",
              "DATA'DATA' data_unquoted'1' comma',' data_unquoted'2 REM X'");

    // Spaces are skipped before an item and after a quoted one; inside and
    // after an unquoted item they are kept. Checked against the C64 ROM, where
    // READ A$,B$ of this line gives "foo" and "bar    "
    lex_check("DATA   \"foo\"  ,   bar    :",
              "DATA'DATA' data_quoted'\"foo\"' comma',' data_unquoted'bar    ' colon':'");
    lex_check("DATA   AB  ,X", "DATA'DATA' data_unquoted'AB  ' comma',' data_unquoted'X'");
    lex_check("DATA A B,C", "DATA'DATA' data_unquoted'A B' comma',' data_unquoted'C'");
    lex_check("DATA \"A\"   ,B", "DATA'DATA' data_quoted'\"A\"' comma',' data_unquoted'B'");

    // Quoted items may hold ',' and ':'
    lex_check("DATA \"A,B:C\",D",
              "DATA'DATA' data_quoted'\"A,B:C\"' comma',' data_unquoted'D'");
    lex_check("DATA \"UNTERMINATED", "DATA'DATA' data_quoted'\"UNTERMINATED'");

    // What follows a quoted item is for the parser to judge
    lex_check("DATA \"A\"B,C",
              "DATA'DATA' data_quoted'\"A\"' data_unquoted'B' comma',' data_unquoted'C'");

    // Empty items
    lex_check("DATA   ", "DATA'DATA' data_unquoted''");
    lex_check("DATA ,", "DATA'DATA' data_unquoted'' comma',' data_unquoted''");
    lex_check("DATA ,1,",
              "DATA'DATA' data_unquoted'' comma',' data_unquoted'1' comma',' "
              "data_unquoted''");
    lex_check("DATA 1,,2",
              "DATA'DATA' data_unquoted'1' comma',' data_unquoted'' comma',' "
              "data_unquoted'2'");
    lex_check("DATA \"A\",,\"B\"",
              "DATA'DATA' data_quoted'\"A\"' comma',' data_unquoted'' comma',' "
              "data_quoted'\"B\"'");

    // ':' ends the statement, and lexing goes back to normal
    lex_check("DATA 1:PRINT 5",
              "DATA'DATA' data_unquoted'1' colon':' PRINT'PRINT' literal_int'5'");
    lex_check("DATA :PRINT 5",
              "DATA'DATA' data_unquoted'' colon':' PRINT'PRINT' literal_int'5'");
    lex_check("DATA 1,:PRINT",
              "DATA'DATA' data_unquoted'1' comma',' data_unquoted'' colon':' "
              "PRINT'PRINT'");
    lex_check("A=1:DATA X Y:GOTO 10",
              "identifier'A' eq'=' literal_int'1' colon':' DATA'DATA' "
              "data_unquoted'X Y' colon':' GOTO'GOTO' line_number'10'");
    lex_check("DATA 1\nPRINT", "DATA'DATA' data_unquoted'1'");

    // A new line starts afresh
    lex_check("A,B", "identifier'A' comma',' identifier'B'");
}


// Whole programs, with lines ending in "\n", "\r\n" or "\r" (as PETSCII text
// from a C64). Each line ends in the
// middle of something, which must not continue on the next line; a digit
// first on the next line is a line number
static void test_prog(void)
{
    lex_check_prog("10 PRINT\n20 GOTO 10\n",
                      "line_number'10' PRINT'PRINT' / "
                      "line_number'20' GOTO'GOTO' line_number'10' /");
    lex_check_prog("10 PRINT\r\n20 GOTO 10",
                      "line_number'10' PRINT'PRINT' / "
                      "line_number'20' GOTO'GOTO' line_number'10'");
    lex_check_prog("10 PRINT\r20 GOTO 10\r",
                      "line_number'10' PRINT'PRINT' / "
                      "line_number'20' GOTO'GOTO' line_number'10' /");
    lex_check_prog("\n\r\n10 END", " / / line_number'10' END'END'");
    lex_check_prog("\r\r\n\n\r10 END", " / / / / line_number'10' END'END'");
    lex_check_prog("10 REM A\r20 DATA 1\r\"30 ?\"X",
                      "line_number'10' REM'REM' / "
                      "line_number'20' DATA'DATA' data_unquoted'1' / "
                      "literal_str'\"30 ?\"' identifier'X'");

    // Names and numbers, with spaces before the end of the line
    lex_check_prog("A \nB", "identifier'A' / identifier'B'");
    lex_check_prog("D A\r\nTA", "identifier'D A'[DA] / identifier'TA'");
    lex_check_prog("?1 \n2", "PRINT'?' literal_int'1' / line_number'2'");
    lex_check_prog("?1.\n5", "PRINT'?' literal_int'1.' / line_number'5'");
    lex_check_prog("?1E\n3", "PRINT'?' literal_int'1E' / line_number'3'");
    lex_check_prog("?1E-\r\n3", "PRINT'?' literal_int'1E-' / line_number'3'");
    lex_check_prog("GOTO 1 \n0", "GOTO'GOTO' line_number'1' / line_number'0'");
    lex_check_prog("IF A THEN\n5", "IF'IF' identifier'A' THEN'THEN' / line_number'5'");

    // Strings, REM and DATA end with the line
    lex_check_prog("?\"OPEN\n?\"X\"",
                      "PRINT'?' literal_str'\"OPEN' / PRINT'?' literal_str'\"X\"'");
    lex_check_prog("REM HELLO\r\nPRINT", "REM'REM' / PRINT'PRINT'");
    lex_check_prog("DATA 1,\n2", "DATA'DATA' data_unquoted'1' comma',' "
                      "data_unquoted'' / line_number'2'");
    lex_check_prog("DATA \"A\n,B", "DATA'DATA' data_quoted'\"A' / "
                      "comma',' identifier'B'");

    // UTF-8, also a bad sequence cut off by the end of the line
    lex_check_prog("?\xCF\x80\n?\xCF\x80", "PRINT'?' pi'\xCF\x80' / PRINT'?' pi'\xCF\x80'");
    lex_check_prog("\xCF\n\x80", "bad'\xCF' / bad'\x80'");
    lex_check_prog("\x80\x80\r\n\x80", "bad'\x80\x80' / bad'\x80'");
}


// Tests of lex.c
void test_lex(void)
{
    test_empty();
    test_chars();
    test_bad();
    test_utf8();
    test_keywords();
    test_crunch();
    test_identifiers();
    test_numbers();
    test_line_numbers();
    test_strings();
    test_rem();
    test_data();
    test_prog();
}
