#include <common/cbuffer.h>
#include <parser/init.h>
#include <parser/lex.h>
#include <parser/token.h>
#include <runtime/char.h>
#include <runtime/unicode.h>
#include <runtime/utf8.h>
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>


// Is it horizontal space?
static inline bool is_hspace(char ch)
{
    return ch == ' ' || ch == '\t';
}


// Does it end the line?
static inline bool is_eol(char ch)
{
    return ch == '\0' || ch == '\r' || ch == '\n';
}


// Position of the end of the line
const char* skip_to_eol(const char* pos)
{
    while (!is_eol(*pos)) {
        ++pos;
    }
    return pos;
}


// Position of the next character that is not horizontal space
static inline const char* skip_hspace(const char* pos)
{
    while (is_hspace(*pos)) {
        ++pos;
    }
    return pos;
}


// Position after the string literal at 'pos': after the closing quote, or at
// the end of the line if the quote is left out
static const char* skip_string(const char* pos)
{
    assert(*pos == '"');
    ++pos;
    while (!is_eol(*pos)) {
        if (*pos++ == '"') {
            break;
        }
    }
    return pos;
}


// Start lexing 'line'
void lex_start(const char* line)
{
    parser.lex.pos = skip_hspace(line);
    parser.lex.tag = t_bol;
    parser.lex.text.len = 0;
    parser.lex.text.str = NULL;
    parser.lex.use_linget = is_digit(*parser.lex.pos);
    parser.lex.in_data = false;
}


// Set the tag of the token, which ends at 'parser.lex.pos'
static inline void set_tag(token_tag tag)
{
    parser.lex.tag = tag;
    parser.lex.text.len = (size_t)(parser.lex.pos - parser.lex.text.str);
}


// Sets 'parser.lex.text.len' and advances 'parser.lex.pos'
typedef void handle_fn(void);


static void handle_eol(void)
{
    // Do not advance 'parser.lex.pos'
    set_tag(t_eol);
}


static void handle_bad_control(void)
{
    // Leaves the text empty, so the control character is not part of it
    set_tag(t_bad);
    ++parser.lex.pos;
}


static void handle_bad(void)
{
    ++parser.lex.pos;
    set_tag(t_bad);
}


// Greek small letter pi, U+03C0
#define PI ((codepoint)0x03C0u)


static void handle_utf8(void)
{
    // A bad sequence is consumed as a whole. The line ends with '\0', '\r' or
    // '\n', none of which is a continuation byte, so decoding stops at the end
    // of the line however large 'max' is
    codepoint code;
    parser.lex.pos += utf8_decode_lenient(&code, parser.lex.pos, SIZE_MAX);
    set_tag(code == PI ? t_pi : t_bad);
}


static void handle_paren_open(void)
{
    ++parser.lex.pos;
    set_tag(t_paren_open);
}


static void handle_paren_close(void)
{
    ++parser.lex.pos;
    set_tag(t_paren_close);
}


static void handle_plus(void)
{
    ++parser.lex.pos;
    set_tag(t_plus);
}


static void handle_minus(void)
{
    ++parser.lex.pos;
    set_tag(t_minus);
}


static void handle_mul(void)
{
    ++parser.lex.pos;
    set_tag(t_mul);
}


static void handle_div(void)
{
    ++parser.lex.pos;
    set_tag(t_div);
}


static void handle_comma(void)
{
    ++parser.lex.pos;
    set_tag(t_comma);
}


static void handle_dollar(void)
{
    ++parser.lex.pos;
    set_tag(t_dollar);
}


static void handle_qmark(void)
{
    ++parser.lex.pos;
    set_tag(t_PRINT);
}


static void handle_colon(void)
{
    ++parser.lex.pos;
    set_tag(t_colon);
    parser.lex.use_linget = false;
}


static void handle_semi(void)
{
    ++parser.lex.pos;
    set_tag(t_semi);
}


static void handle_eq(void)
{
    ++parser.lex.pos;
    set_tag(t_eq);
}


static void handle_lt(void)
{
    ++parser.lex.pos;
    set_tag(t_lt);
}


static void handle_gt(void)
{
    ++parser.lex.pos;
    set_tag(t_gt);
}


static void handle_caret(void)
{
    ++parser.lex.pos;
    set_tag(t_caret);
}


static void handle_hash(void)
{
    ++parser.lex.pos;
    set_tag(t_hash);
}


static void handle_percent(void)
{
    ++parser.lex.pos;
    set_tag(t_percent);
}


static void handle_at(void)
{
    ++parser.lex.pos;
    set_tag(t_pi);
}


// Copy the character at 'pos' to 'parser.lex.no_spaces', and advance
// 'parser.lex.pos' past it. Returns the position of the next non-space
static const char* copy_char(const char* pos)
{
    cbuf_putc(&parser.lex.no_spaces, *pos++);
    parser.lex.pos = pos;
    return skip_hspace(pos);
}


// Copy digits, possibly separated by spaces, as copy_char() does
static const char* copy_digits(const char* pos)
{
    while (is_digit(*pos)) {
        pos = copy_char(pos);
    }
    return pos;
}


// Number in an expression, as FIN on the C64. Spaces are allowed anywhere
static void get_number(void)
{
    const char* pos = parser.lex.pos;
    token_tag   tag = t_literal_int;

    cbuf_clear(&parser.lex.no_spaces);
    pos = copy_digits(pos);

    if (*pos == '.') {
        pos = copy_char(pos);
        if (is_digit(*pos)) {
            tag = t_literal_float;
            pos = copy_digits(pos);
        }
    }

    if (to_upper(*pos) == 'E' && kw_match(pos) == NULL) {
        pos = copy_char(pos);
        if (is_sign(*pos)) {
            pos = copy_char(pos);
        }
        if (is_digit(*pos)) {
            tag = t_literal_float;
            copy_digits(pos);
        }
    }

    set_tag(tag);
}


// Line number, as LINGET on the C64: digits only, spaces between them allowed
static void get_line_number(void)
{
    cbuf_clear(&parser.lex.no_spaces);
    copy_digits(parser.lex.pos);
    if (parser.lex.tag == t_bol) {
        parser.lex.use_linget = false;
    }
    set_tag(t_line_number);
}


static void handle_digit(void)
{
    if (parser.lex.use_linget) {    // TODO: Handle IF...THEN <line>
        get_line_number();
    } else {
        get_number();
    }
}


static void handle_dot(void)
{
    get_number();
}


static void handle_letter(void)
{
    const char* pos = parser.lex.pos;
    const keyword* kw = kw_match(pos);
    if (kw) {
        parser.lex.pos += kw->len;
        set_tag(kw->tag);
        switch (kw->special) {
            case kw_use_linget:
                parser.lex.use_linget = true;
                break;
            case kw_skip_to_eol:
                parser.lex.pos = skip_to_eol(parser.lex.pos);
                break;
            case kw_data:
                parser.lex.in_data = true;
                break;
            default:
                break;
        }
        return;
    }

    cbuf_clear(&parser.lex.no_spaces);
    cbuf_putc(&parser.lex.no_spaces, *pos);
    for (;;) {
        const char* old_pos = pos;
        pos = skip_hspace(pos + 1);
        char ch = *pos;
        if (!is_alnum(ch) || kw_match(pos)) {
            parser.lex.pos = old_pos + 1;
            set_tag(t_identifier);
            return;
        }
        cbuf_putc(&parser.lex.no_spaces, ch);
    }
}


static void handle_T(void)
{
    handle_letter();
    if (parser.lex.tag == t_THEN && is_digit(*skip_hspace(parser.lex.pos))) {
        parser.lex.use_linget = true;
    }
}


static void handle_quote(void)
{
    parser.lex.pos = skip_string(parser.lex.pos);
    set_tag(t_literal_str);
}


static handle_fn* const jump_table[256] = {
    handle_eol,           // 00
    handle_bad_control,   // 01
    handle_bad_control,   // 02
    handle_bad_control,   // 03
    handle_bad_control,   // 04
    handle_bad_control,   // 05
    handle_bad_control,   // 06
    handle_bad_control,   // 07
    handle_bad_control,   // 08
    handle_bad_control,   // 09
    handle_eol,           // 0A
    handle_bad_control,   // 0B
    handle_bad_control,   // 0C
    handle_eol,           // 0D
    handle_bad_control,   // 0E
    handle_bad_control,   // 0F
    handle_bad_control,   // 10
    handle_bad_control,   // 11
    handle_bad_control,   // 12
    handle_bad_control,   // 13
    handle_bad_control,   // 14
    handle_bad_control,   // 15
    handle_bad_control,   // 16
    handle_bad_control,   // 17
    handle_bad_control,   // 18
    handle_bad_control,   // 19
    handle_bad_control,   // 1A
    handle_bad_control,   // 1B
    handle_bad_control,   // 1C
    handle_bad_control,   // 1D
    handle_bad_control,   // 1E
    handle_bad_control,   // 1F
    handle_bad,           // 20  ' '
    handle_bad,           // 21  '!'
    handle_quote,         // 22  '"'
    handle_hash,          // 23  '#'
    handle_dollar,        // 24  '$'
    handle_percent,       // 25  '%'
    handle_bad,           // 26  '&'
    handle_bad,           // 27  '\''
    handle_paren_open,    // 28  '('
    handle_paren_close,   // 29  ')'
    handle_mul,           // 2A  '*'
    handle_plus,          // 2B  '+'
    handle_comma,         // 2C  ','
    handle_minus,         // 2D  '-'
    handle_dot,           // 2E  '.'
    handle_div,           // 2F  '/'
    handle_digit,         // 30  '0'
    handle_digit,         // 31  '1'
    handle_digit,         // 32  '2'
    handle_digit,         // 33  '3'
    handle_digit,         // 34  '4'
    handle_digit,         // 35  '5'
    handle_digit,         // 36  '6'
    handle_digit,         // 37  '7'
    handle_digit,         // 38  '8'
    handle_digit,         // 39  '9'
    handle_colon,         // 3A  ':'
    handle_semi,          // 3B  ';'
    handle_lt,            // 3C  '<'
    handle_eq,            // 3D  '='
    handle_gt,            // 3E  '>'
    handle_qmark,         // 3F  '?'
    handle_at,            // 40  '@'    alternative to pi
    handle_letter,        // 41  'A'
    handle_letter,        // 42  'B'
    handle_letter,        // 43  'C'
    handle_letter,        // 44  'D'
    handle_letter,        // 45  'E'
    handle_letter,        // 46  'F'
    handle_letter,        // 47  'G'
    handle_letter,        // 48  'H'
    handle_letter,        // 49  'I'
    handle_letter,        // 4A  'J'
    handle_letter,        // 4B  'K'
    handle_letter,        // 4C  'L'
    handle_letter,        // 4D  'M'
    handle_letter,        // 4E  'N'
    handle_letter,        // 4F  'O'
    handle_letter,        // 50  'P'
    handle_letter,        // 51  'Q'
    handle_letter,        // 52  'R'
    handle_letter,        // 53  'S'
    handle_T,             // 54  'T'
    handle_letter,        // 55  'U'
    handle_letter,        // 56  'V'
    handle_letter,        // 57  'W'
    handle_letter,        // 58  'X'
    handle_letter,        // 59  'Y'
    handle_letter,        // 5A  'Z'
    handle_bad,           // 5B  '['
    handle_bad,           // 5C  '\\'
    handle_bad,           // 5D  ']'
    handle_caret,         // 5E  '^'
    handle_bad,           // 5F  '_'
    handle_bad,           // 60  '`'
    handle_letter,        // 61  'a'
    handle_letter,        // 62  'b'
    handle_letter,        // 63  'c'
    handle_letter,        // 64  'd'
    handle_letter,        // 65  'e'
    handle_letter,        // 66  'f'
    handle_letter,        // 67  'g'
    handle_letter,        // 68  'h'
    handle_letter,        // 69  'i'
    handle_letter,        // 6A  'j'
    handle_letter,        // 6B  'k'
    handle_letter,        // 6C  'l'
    handle_letter,        // 6D  'm'
    handle_letter,        // 6E  'n'
    handle_letter,        // 6F  'o'
    handle_letter,        // 70  'p'
    handle_letter,        // 71  'q'
    handle_letter,        // 72  'r'
    handle_letter,        // 73  's'
    handle_T,             // 74  't'
    handle_letter,        // 75  'u'
    handle_letter,        // 76  'v'
    handle_letter,        // 77  'w'
    handle_letter,        // 78  'x'
    handle_letter,        // 79  'y'
    handle_letter,        // 7A  'z'
    handle_bad,           // 7B  '{'
    handle_bad,           // 7C  '|'
    handle_bad,           // 7D  '}'
    handle_bad,           // 7E  '~'
    handle_bad,           // 7F
    handle_utf8,          // 80
    handle_utf8,          // 81
    handle_utf8,          // 82
    handle_utf8,          // 83
    handle_utf8,          // 84
    handle_utf8,          // 85
    handle_utf8,          // 86
    handle_utf8,          // 87
    handle_utf8,          // 88
    handle_utf8,          // 89
    handle_utf8,          // 8A
    handle_utf8,          // 8B
    handle_utf8,          // 8C
    handle_utf8,          // 8D
    handle_utf8,          // 8E
    handle_utf8,          // 8F
    handle_utf8,          // 90
    handle_utf8,          // 91
    handle_utf8,          // 92
    handle_utf8,          // 93
    handle_utf8,          // 94
    handle_utf8,          // 95
    handle_utf8,          // 96
    handle_utf8,          // 97
    handle_utf8,          // 98
    handle_utf8,          // 99
    handle_utf8,          // 9A
    handle_utf8,          // 9B
    handle_utf8,          // 9C
    handle_utf8,          // 9D
    handle_utf8,          // 9E
    handle_utf8,          // 9F
    handle_utf8,          // A0
    handle_utf8,          // A1
    handle_utf8,          // A2
    handle_utf8,          // A3
    handle_utf8,          // A4
    handle_utf8,          // A5
    handle_utf8,          // A6
    handle_utf8,          // A7
    handle_utf8,          // A8
    handle_utf8,          // A9
    handle_utf8,          // AA
    handle_utf8,          // AB
    handle_utf8,          // AC
    handle_utf8,          // AD
    handle_utf8,          // AE
    handle_utf8,          // AF
    handle_utf8,          // B0
    handle_utf8,          // B1
    handle_utf8,          // B2
    handle_utf8,          // B3
    handle_utf8,          // B4
    handle_utf8,          // B5
    handle_utf8,          // B6
    handle_utf8,          // B7
    handle_utf8,          // B8
    handle_utf8,          // B9
    handle_utf8,          // BA
    handle_utf8,          // BB
    handle_utf8,          // BC
    handle_utf8,          // BD
    handle_utf8,          // BE
    handle_utf8,          // BF
    handle_utf8,          // C0
    handle_utf8,          // C1
    handle_utf8,          // C2
    handle_utf8,          // C3
    handle_utf8,          // C4
    handle_utf8,          // C5
    handle_utf8,          // C6
    handle_utf8,          // C7
    handle_utf8,          // C8
    handle_utf8,          // C9
    handle_utf8,          // CA
    handle_utf8,          // CB
    handle_utf8,          // CC
    handle_utf8,          // CD
    handle_utf8,          // CE
    handle_utf8,          // CF
    handle_utf8,          // D0
    handle_utf8,          // D1
    handle_utf8,          // D2
    handle_utf8,          // D3
    handle_utf8,          // D4
    handle_utf8,          // D5
    handle_utf8,          // D6
    handle_utf8,          // D7
    handle_utf8,          // D8
    handle_utf8,          // D9
    handle_utf8,          // DA
    handle_utf8,          // DB
    handle_utf8,          // DC
    handle_utf8,          // DD
    handle_utf8,          // DE
    handle_utf8,          // DF
    handle_utf8,          // E0
    handle_utf8,          // E1
    handle_utf8,          // E2
    handle_utf8,          // E3
    handle_utf8,          // E4
    handle_utf8,          // E5
    handle_utf8,          // E6
    handle_utf8,          // E7
    handle_utf8,          // E8
    handle_utf8,          // E9
    handle_utf8,          // EA
    handle_utf8,          // EB
    handle_utf8,          // EC
    handle_utf8,          // ED
    handle_utf8,          // EE
    handle_utf8,          // EF
    handle_utf8,          // F0
    handle_utf8,          // F1
    handle_utf8,          // F2
    handle_utf8,          // F3
    handle_utf8,          // F4
    handle_utf8,          // F5
    handle_utf8,          // F6
    handle_utf8,          // F7
    handle_utf8,          // F8
    handle_utf8,          // F9
    handle_utf8,          // FA
    handle_utf8,          // FB
    handle_utf8,          // FC
    handle_utf8,          // FD
    handle_utf8,          // FE
    handle_utf8,          // FF
};


// Advance 'parser.lex.pos' to the end of an unquoted DATA item
static void lex_data_unquoted(void)
{
    for (;;) {
        char ch = *parser.lex.pos;
        if (ch == ',' || ch == ':' || is_eol(ch)) {
            return;
        }
        ++parser.lex.pos;
    }
}


// Next token in a DATA statement
static void lex_data_next(void)
{
    char ch = *parser.lex.pos;
    if ((parser.lex.tag == t_DATA || parser.lex.tag == t_comma)
        && (ch == ',' || ch == ':' || is_eol(ch))) {
        // Empty item; do not advance
        set_tag(t_data_unquoted);
        return;
    }
    if (ch == '"') {
        parser.lex.pos = skip_string(parser.lex.pos);
        set_tag(t_data_quoted);
        return;
    }
    if (ch == ',') {
        ++parser.lex.pos;
        set_tag(t_comma);
        return;
    }
    if (ch == ':') {
        ++parser.lex.pos;
        parser.lex.in_data = false;
        set_tag(t_colon);
        return;
    }
    if (is_eol(ch)) {
        set_tag(t_eol);
        return;
    }
    lex_data_unquoted();
    set_tag(t_data_unquoted);
}


// Next token on the line
void lex_next(void)
{
    parser.lex.pos = skip_hspace(parser.lex.pos);
    parser.lex.text.str = parser.lex.pos;
    if (parser.lex.in_data) {
        lex_data_next();
    } else {
        char ch = *parser.lex.pos;
        jump_table[(unsigned char)ch]();
    }
}
