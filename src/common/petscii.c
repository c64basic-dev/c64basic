#include <common/cbuffer.h>
#include <common/init.h>
#include <common/message.h>
#include <common/petscii.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>


//=============================================================================
//  Characters
//=============================================================================

// Unicode for a PETSCII code in the current character set
codepoint petscii_to_unicode(unsigned char code)
{
    return petscii_unicode(common.petscii.charset, code);
}


//=============================================================================
//  Control codes
//=============================================================================

// A name of a control code
typedef struct {
    unsigned char code;
    const char*   name;
} control_entry;


// Names from petcat (VICE), as written by petscii_decrunch(). CTRL-A and so on are
// handled separately
static const control_entry names[] = {
    {   0, "NULL"   },
    {   3, "STOP"   },
    {   5, "WHT"    },
    {   8, "DISH"   },
    {   9, "ENSH"   },
    {  13, "RETURN" },
    {  14, "SWLC"   },
    {  17, "DOWN"   },
    {  18, "RVON"   },
    {  19, "HOME"   },
    {  20, "DEL"    },
    {  27, "ESC"    },
    {  28, "RED"    },
    {  29, "RGHT"   },
    {  30, "GRN"    },
    {  31, "BLU"    },
    { 129, "ORNG"   },
    { 133, "F1"     },
    { 134, "F3"     },
    { 135, "F5"     },
    { 136, "F7"     },
    { 137, "F2"     },
    { 138, "F4"     },
    { 139, "F6"     },
    { 140, "F8"     },
    { 141, "STRET"  },
    { 142, "SWUC"   },
    { 144, "BLK"    },
    { 145, "UP"     },
    { 146, "RVOF"   },
    { 147, "CLR"    },
    { 148, "INST"   },
    { 149, "BRN"    },
    { 150, "LRED"   },
    { 151, "GRY1"   },
    { 152, "GRY2"   },
    { 153, "LGRN"   },
    { 154, "LBLU"   },
    { 155, "GRY3"   },
    { 156, "PUR"    },
    { 157, "LEFT"   },
    { 158, "YEL"    },
    { 159, "CYN"    },
};


// Aliases used by other tools and in printed listings, only recognized
static const control_entry aliases[] = {
    {   5, "WHITE"         },
    {   8, "ALTDIS"        },
    {   9, "ALTENA"        },
    {  12, "\\F"           },
    {  13, "\\N"           },
    {  13, "\\R"           },
    {  14, "LOWER"         },
    {  17, "CRSR DOWN"     },
    {  17, "CURSOR DOWN"   },
    {  18, "REVERSE ON"    },
    {  18, "RVS ON"        },
    {  18, "RVRS ON"       },
    {  20, "DELETE"        },
    {  20, "BACKSPACE"     },
    {  29, "RIGHT"         },
    {  29, "CRSR RIGHT"    },
    {  29, "CURSOR RIGHT"  },
    {  30, "GREEN"         },
    {  31, "BLUE"          },
    { 129, "ORANGE"        },
    { 141, "SHIFT RETURN"  },
    { 141, "SHFT RET"      },
    { 142, "UPPER"         },
    { 144, "BLACK"         },
    { 145, "CRSR UP"       },
    { 145, "CURSOR UP"     },
    { 146, "REVERSE OFF"   },
    { 146, "RVS OFF"       },
    { 146, "RVRS OFF"      },
    { 147, "CLEAR"         },
    { 148, "INSERT"        },
    { 149, "BROWN"         },
    { 150, "PINK"          },
    { 150, "LT. RED"       },
    { 150, "LIGHT RED"     },
    { 151, "DARK GRAY"     },
    { 151, "DARK GREY"     },
    { 151, "GRAY1"         },
    { 151, "GREY1"         },
    { 152, "GRAY"          },
    { 152, "GREY"          },
    { 152, "GRAY2"         },
    { 152, "GREY2"         },
    { 153, "LT. GREEN"     },
    { 153, "LIGHT GREEN"   },
    { 154, "LT. BLUE"      },
    { 154, "LIGHT BLUE"    },
    { 155, "LIGHT GRAY"    },
    { 155, "LIGHT GREY"    },
    { 155, "GRAY3"         },
    { 155, "GREY3"         },
    { 156, "PURPLE"        },
    { 157, "CRSR LEFT"     },
    { 157, "CURSOR LEFT"   },
    { 158, "YELLOW"        },
    { 159, "CYAN"          },
};


// Is it a control code?
static inline bool is_control(unsigned char code)
{
    return code < 0x20 || (code >= 0x80 && code < 0xA0);
}


// Names "CTRL-A" to "CTRL-Z" for codes 1-26 without a name of their own
static const char* const ctrl_names[26] = {
    "CTRL-A", "CTRL-B", "CTRL-C", "CTRL-D", "CTRL-E", "CTRL-F", "CTRL-G",
    "CTRL-H", "CTRL-I", "CTRL-J", "CTRL-K", "CTRL-L", "CTRL-M", "CTRL-N",
    "CTRL-O", "CTRL-P", "CTRL-Q", "CTRL-R", "CTRL-S", "CTRL-T", "CTRL-U",
    "CTRL-V", "CTRL-W", "CTRL-X", "CTRL-Y", "CTRL-Z",
};


// Name of a control code as written by petscii_decrunch(); NULL if it has none
const char* petscii_control_name(unsigned char code)
{
    for (size_t i = 0; i < elements(names); ++i) {
        if (names[i].code == code) {
            return names[i].name;
        }
    }
    return (code >= 1 && code <= 26) ? ctrl_names[code - 1] : NULL;
}


// Code for "CTRL-" or "CT " and a letter, ignoring case; 0 if it is not
static unsigned char ctrl_code(char_range name)
{
    if (name.len == 6 && iequals_rz(range_n(name.str, 5), "CTRL-")
                      && is_alpha(name.str[5])) {
        return (unsigned char)(to_upper(name.str[5]) - 'A' + 1);
    }
    if (name.len == 4 && iequals_rz(range_n(name.str, 3), "CT ")
                      && is_alpha(name.str[3])) {
        return (unsigned char)(to_upper(name.str[3]) - 'A' + 1);
    }
    return 0;
}


// Recognize a control code written in braces at 'text'
size_t petscii_control_parse(codepoint* code, char_range text)
{
    if (text.len < 2 || text.str[0] != '{') {
        return 0;
    }
    const char* close = (const char*)memchr(text.str + 1, '}', text.len - 1);
    if (close == NULL) {
        return 0;
    }
    char_range name = range_begin_end(text.str + 1, close);
    size_t len = (size_t)(close - text.str) + 1;

    for (size_t i = 0; i < elements(names); ++i) {
        if (iequals_rz(name, names[i].name)) {
            *code = names[i].code;
            return len;
        }
    }
    for (size_t i = 0; i < elements(aliases); ++i) {
        if (iequals_rz(name, aliases[i].name)) {
            *code = aliases[i].code;
            return len;
        }
    }
    unsigned char ctrl = ctrl_code(name);
    if (ctrl) {
        *code = ctrl;
        return len;
    }
    if (iequals_rz(name, "SPACE")) {
        *code = ' ';
        return len;
    }
    return 0;
}


//=============================================================================
//  Decrunching
//=============================================================================

// Keywords of Commodore 64 BASIC V2, for tokens 0x80 to 0xCB
static const char* const keywords[] = {
    "END", "FOR", "NEXT", "DATA", "INPUT#", "INPUT", "DIM", "READ",
    "LET", "GOTO", "RUN", "IF", "RESTORE", "GOSUB", "RETURN", "REM",
    "STOP", "ON", "WAIT", "LOAD", "SAVE", "VERIFY", "DEF", "POKE",
    "PRINT#", "PRINT", "CONT", "LIST", "CLR", "CMD", "SYS", "OPEN",
    "CLOSE", "GET", "NEW", "TAB(", "TO", "FN", "SPC(", "THEN",
    "NOT", "STEP", "+", "-", "*", "/", "^", "AND",
    "OR", ">", "=", "<", "SGN", "INT", "ABS", "USR",
    "FRE", "POS", "SQR", "RND", "LOG", "EXP", "COS", "SIN",
    "TAN", "ATN", "PEEK", "LEN", "STR$", "VAL", "ASC", "CHR$",
    "LEFT$", "RIGHT$", "MID$", "GO",
};


// First token, and the byte for pi outside strings
#define FIRST_TOKEN 0x80
#define PI_BYTE     0xFF


// Append a code point as UTF-8
static void put_codepoint(char_buffer* buf, codepoint code)
{
    char utf8[4];
    cbuf_putn(buf, utf8, utf8_encode(utf8, code));
}


// Append a control code in braces
static void put_control(char_buffer* buf, unsigned char code)
{
    cbuf_putc(buf, '{');
    const char* name = petscii_control_name(code);
    if (name) {
        for (const char* pos = name; *pos; ++pos) {
            cbuf_putc(buf, common.petscii.lower_names ? to_lower(*pos) : *pos);
        }
    } else {
        digit_buffer digits;
        cbuf_putc(buf, '$');
        cbuf_putz(buf, uint8_to_hex(&digits, code));
    }
    cbuf_putc(buf, '}');
}


// Append a character. Outside strings, letters are always in upper case, as
// that is how BASIC reads them
static void put_char(char_buffer* buf, unsigned char code, bool in_string)
{
    if (is_control(code)) {
        put_control(buf, code);
    } else if (!in_string && is_upper((char)code)) {
        cbuf_putc(buf, (char)code);
    } else {
        put_codepoint(buf, petscii_to_unicode(code));
    }
}


// Append the text of one line, from 'begin' to 'end', which holds no '\0'.
// Outside strings, tokens are expanded, also after REM, as LIST does. A byte
// from 0xCC to 0xFE is not a token, and is written as {$CC} and so on
static void put_line(char_buffer* buf, const unsigned char* begin,
                     const unsigned char* end)
{
    bool in_string = false;
    for (const unsigned char* pos = begin; pos < end; ++pos) {
        unsigned char code = *pos;
        if (code == '"') {
            in_string = !in_string;
            cbuf_putc(buf, '"');
        } else if (in_string || code < FIRST_TOKEN) {
            put_char(buf, code, in_string);
        } else if (code < FIRST_TOKEN + elements(keywords)) {
            cbuf_putz(buf, keywords[code - FIRST_TOKEN]);
        } else if (code == PI_BYTE) {
            put_codepoint(buf, petscii_to_unicode(code));
        } else {
            put_control(buf, code);
        }
    }
}


// Load address of a BASIC program on the Commodore 64
#define BASIC_START 0x0801


// Is 'data' a program saved on a Commodore 64, starting at $0801?
bool petscii_is_crunched(const char* data, size_t size)
{
    return size >= 2
        && (unsigned char)data[0] == (BASIC_START & 0xFF)
        && (unsigned char)data[1] == (BASIC_START >> 8);
}


// Read a little-endian 16-bit number
// TODO: move into RUNTIME somewhere. It is useful for eg. PEEK
static uint16_t get_word(const unsigned char* pos)
{
    return (uint16_t)pos[0] | ((uint16_t)pos[1] << 8);
}


// Convert a program saved on a Commodore 64 to text. Each line is a link to
// the next line, a line number and the text up to a '\0'. The links are not
// used, as they are recomputed when a program is loaded on a Commodore 64,
// except that a link of 0 ends the program. A missing end is accepted
void petscii_decrunch(char_buffer* buf, const char* data, size_t size,
              const char* path)
{
    const unsigned char* pos = (const unsigned char*)data + 2;
    const unsigned char* end = (const unsigned char*)data + size;
    while (end - pos >= 2 && get_word(pos) != 0) {
        if (end - pos < 4) {
            msg_error("Bad program file \"$Z\": cut off in a line number", path);
        }
        size_t number = get_word(pos + 2);
        const unsigned char* text = pos + 4;
        const unsigned char* eol = (const unsigned char*)
            memchr(text, '\0', (size_t)(end - text));
        if (eol == NULL) {
            msg_error("Bad program file \"$Z\": line $N is cut off", path, number);
        }
        digit_buffer digits;
        cbuf_putz(buf, uint_to_dec(&digits, number));
        cbuf_putc(buf, ' ');
        put_line(buf, text, eol);
        cbuf_putc(buf, '\n');
        pos = eol + 1;
    }
}
