#include <common/cbuffer.h>
#include <common/filename.h>
#include <common/init.h>
#include <common/io.h>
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

// PETSCII to Unicode, one table per character set, after the tables in the
// Wikipedia article on PETSCII (Unicode 13.0 and later). Control codes map to
// the control character with the same number. 0xC0-0xDF repeat 0x60-0x7F,
// and 0xE0-0xFE repeat 0xA0-0xBE; 0xFF is pi. In the lower and upper case
// set, 0x7E, 0xDE and 0xFF are U+1FB96 (inverse checker board), a choice
// noted as a limitation in etc/petscii.txt
static const codepoint upper_graphics[256] = {
    0x00000, 0x00001, 0x00002, 0x00003, 0x00004, 0x00005, 0x00006, 0x00007,  // 00
    0x00008, 0x00009, 0x0000A, 0x0000B, 0x0000C, 0x0000D, 0x0000E, 0x0000F,  // 08
    0x00010, 0x00011, 0x00012, 0x00013, 0x00014, 0x00015, 0x00016, 0x00017,  // 10
    0x00018, 0x00019, 0x0001A, 0x0001B, 0x0001C, 0x0001D, 0x0001E, 0x0001F,  // 18
    0x00020, 0x00021, 0x00022, 0x00023, 0x00024, 0x00025, 0x00026, 0x00027,  // 20
    0x00028, 0x00029, 0x0002A, 0x0002B, 0x0002C, 0x0002D, 0x0002E, 0x0002F,  // 28
    0x00030, 0x00031, 0x00032, 0x00033, 0x00034, 0x00035, 0x00036, 0x00037,  // 30
    0x00038, 0x00039, 0x0003A, 0x0003B, 0x0003C, 0x0003D, 0x0003E, 0x0003F,  // 38
    0x00040, 0x00041, 0x00042, 0x00043, 0x00044, 0x00045, 0x00046, 0x00047,  // 40
    0x00048, 0x00049, 0x0004A, 0x0004B, 0x0004C, 0x0004D, 0x0004E, 0x0004F,  // 48
    0x00050, 0x00051, 0x00052, 0x00053, 0x00054, 0x00055, 0x00056, 0x00057,  // 50
    0x00058, 0x00059, 0x0005A, 0x0005B, 0x000A3, 0x0005D, 0x02191, 0x02190,  // 58
    0x02500, 0x02660, 0x1FB72, 0x1FB78, 0x1FB77, 0x1FB76, 0x1FB7A, 0x1FB71,  // 60
    0x1FB74, 0x0256E, 0x02570, 0x0256F, 0x1FB7C, 0x02572, 0x02571, 0x1FB7D,  // 68
    0x1FB7E, 0x025CF, 0x1FB7B, 0x02665, 0x1FB70, 0x0256D, 0x02573, 0x025CB,  // 70
    0x02663, 0x1FB75, 0x02666, 0x0253C, 0x1FB8C, 0x02502, 0x003C0, 0x025E5,  // 78
    0x00080, 0x00081, 0x00082, 0x00083, 0x00084, 0x00085, 0x00086, 0x00087,  // 80
    0x00088, 0x00089, 0x0008A, 0x0008B, 0x0008C, 0x0008D, 0x0008E, 0x0008F,  // 88
    0x00090, 0x00091, 0x00092, 0x00093, 0x00094, 0x00095, 0x00096, 0x00097,  // 90
    0x00098, 0x00099, 0x0009A, 0x0009B, 0x0009C, 0x0009D, 0x0009E, 0x0009F,  // 98
    0x000A0, 0x0258C, 0x02584, 0x02594, 0x02581, 0x0258F, 0x02592, 0x02595,  // A0
    0x1FB8F, 0x025E4, 0x1FB87, 0x0251C, 0x02597, 0x02514, 0x02510, 0x02582,  // A8
    0x0250C, 0x02534, 0x0252C, 0x02524, 0x0258E, 0x0258D, 0x1FB88, 0x1FB82,  // B0
    0x1FB83, 0x02583, 0x1FB7F, 0x02596, 0x0259D, 0x02518, 0x02598, 0x0259A,  // B8
    0x02500, 0x02660, 0x1FB72, 0x1FB78, 0x1FB77, 0x1FB76, 0x1FB7A, 0x1FB71,  // C0
    0x1FB74, 0x0256E, 0x02570, 0x0256F, 0x1FB7C, 0x02572, 0x02571, 0x1FB7D,  // C8
    0x1FB7E, 0x025CF, 0x1FB7B, 0x02665, 0x1FB70, 0x0256D, 0x02573, 0x025CB,  // D0
    0x02663, 0x1FB75, 0x02666, 0x0253C, 0x1FB8C, 0x02502, 0x003C0, 0x025E5,  // D8
    0x000A0, 0x0258C, 0x02584, 0x02594, 0x02581, 0x0258F, 0x02592, 0x02595,  // E0
    0x1FB8F, 0x025E4, 0x1FB87, 0x0251C, 0x02597, 0x02514, 0x02510, 0x02582,  // E8
    0x0250C, 0x02534, 0x0252C, 0x02524, 0x0258E, 0x0258D, 0x1FB88, 0x1FB82,  // F0
    0x1FB83, 0x02583, 0x1FB7F, 0x02596, 0x0259D, 0x02518, 0x02598, 0x003C0,  // F8
};

static const codepoint lower_upper[256] = {
    0x00000, 0x00001, 0x00002, 0x00003, 0x00004, 0x00005, 0x00006, 0x00007,  // 00
    0x00008, 0x00009, 0x0000A, 0x0000B, 0x0000C, 0x0000D, 0x0000E, 0x0000F,  // 08
    0x00010, 0x00011, 0x00012, 0x00013, 0x00014, 0x00015, 0x00016, 0x00017,  // 10
    0x00018, 0x00019, 0x0001A, 0x0001B, 0x0001C, 0x0001D, 0x0001E, 0x0001F,  // 18
    0x00020, 0x00021, 0x00022, 0x00023, 0x00024, 0x00025, 0x00026, 0x00027,  // 20
    0x00028, 0x00029, 0x0002A, 0x0002B, 0x0002C, 0x0002D, 0x0002E, 0x0002F,  // 28
    0x00030, 0x00031, 0x00032, 0x00033, 0x00034, 0x00035, 0x00036, 0x00037,  // 30
    0x00038, 0x00039, 0x0003A, 0x0003B, 0x0003C, 0x0003D, 0x0003E, 0x0003F,  // 38
    0x00040, 0x00061, 0x00062, 0x00063, 0x00064, 0x00065, 0x00066, 0x00067,  // 40
    0x00068, 0x00069, 0x0006A, 0x0006B, 0x0006C, 0x0006D, 0x0006E, 0x0006F,  // 48
    0x00070, 0x00071, 0x00072, 0x00073, 0x00074, 0x00075, 0x00076, 0x00077,  // 50
    0x00078, 0x00079, 0x0007A, 0x0005B, 0x000A3, 0x0005D, 0x02191, 0x02190,  // 58
    0x02500, 0x00041, 0x00042, 0x00043, 0x00044, 0x00045, 0x00046, 0x00047,  // 60
    0x00048, 0x00049, 0x0004A, 0x0004B, 0x0004C, 0x0004D, 0x0004E, 0x0004F,  // 68
    0x00050, 0x00051, 0x00052, 0x00053, 0x00054, 0x00055, 0x00056, 0x00057,  // 70
    0x00058, 0x00059, 0x0005A, 0x0253C, 0x1FB8C, 0x02502, 0x1FB96, 0x1FB98,  // 78
    0x00080, 0x00081, 0x00082, 0x00083, 0x00084, 0x00085, 0x00086, 0x00087,  // 80
    0x00088, 0x00089, 0x0008A, 0x0008B, 0x0008C, 0x0008D, 0x0008E, 0x0008F,  // 88
    0x00090, 0x00091, 0x00092, 0x00093, 0x00094, 0x00095, 0x00096, 0x00097,  // 90
    0x00098, 0x00099, 0x0009A, 0x0009B, 0x0009C, 0x0009D, 0x0009E, 0x0009F,  // 98
    0x000A0, 0x0258C, 0x02584, 0x02594, 0x02581, 0x0258F, 0x02592, 0x02595,  // A0
    0x1FB8F, 0x1FB99, 0x1FB87, 0x0251C, 0x02597, 0x02514, 0x02510, 0x02582,  // A8
    0x0250C, 0x02534, 0x0252C, 0x02524, 0x0258E, 0x0258D, 0x1FB88, 0x1FB82,  // B0
    0x1FB83, 0x02583, 0x02713, 0x02596, 0x0259D, 0x02518, 0x02598, 0x0259A,  // B8
    0x02500, 0x00041, 0x00042, 0x00043, 0x00044, 0x00045, 0x00046, 0x00047,  // C0
    0x00048, 0x00049, 0x0004A, 0x0004B, 0x0004C, 0x0004D, 0x0004E, 0x0004F,  // C8
    0x00050, 0x00051, 0x00052, 0x00053, 0x00054, 0x00055, 0x00056, 0x00057,  // D0
    0x00058, 0x00059, 0x0005A, 0x0253C, 0x1FB8C, 0x02502, 0x1FB96, 0x1FB98,  // D8
    0x000A0, 0x0258C, 0x02584, 0x02594, 0x02581, 0x0258F, 0x02592, 0x02595,  // E0
    0x1FB8F, 0x1FB99, 0x1FB87, 0x0251C, 0x02597, 0x02514, 0x02510, 0x02582,  // E8
    0x0250C, 0x02534, 0x0252C, 0x02524, 0x0258E, 0x0258D, 0x1FB88, 0x1FB82,  // F0
    0x1FB83, 0x02583, 0x02713, 0x02596, 0x0259D, 0x02518, 0x02598, 0x1FB96,  // F8
};


// Unicode for a PETSCII code in the current character set
codepoint petscii_to_unicode(unsigned char code)
{
    return common.petscii.charset == petscii_lower_upper
        ? lower_upper[code]
        : upper_graphics[code];
}


//=============================================================================
//  Control codes
//=============================================================================

// A name of a control code
typedef struct {
    unsigned char code;
    const char*   name;
} control_entry;


// Names from petcat (VICE), as written by decrunch(). CTRL-A and so on are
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


// Name of a control code as written by decrunch(); NULL if it has none
const char* control_name(unsigned char code)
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
size_t control_parse(codepoint* code, char_range text)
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
    const char* name = control_name(code);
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
bool is_crunched(const char* data, size_t size)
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
void decrunch(char_buffer* buf, const char* data, size_t size,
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


//=============================================================================
//  Loading
//=============================================================================

// Read a BASIC program into 'buf'
bool load_basic(char_buffer* buf, const file_spec* spec, char_range dir,
                const char** path)
{
    io_file file;
    if (!open_program(&file, spec, dir)) {
        return false;
    }
    if (path) {
        *path = file.path;
    }

    // All of it is read before anything is done with it, so the file is
    // closed if that gives an error
    io_seek_end(&file);
    size_t size = io_tell(&file);
    io_seek_begin(&file);
    // A global buffer is used, so it is not lost when an error goes on at
    // common.on_error while it is in use
    char_buffer* contents = &common.basic_file;
    cbuf_clear(contents);
    if (size) {
        io_read_exact(&file, cbuf_resize(contents, size), size);
    }
    io_close(&file);

    const char* data = cbuf_getz(contents);
    if (is_crunched(data, size)) {
        decrunch(buf, data, size, file.path);
    } else {
        path_parts parts;
        path_split(&parts, file.path);
        if (iequals_rz(path_extension(&parts), ".prg")) {
            msg_error("\"$Z\" is not a BASIC program saved on a Commodore 64",
                      file.path);
        }
        cbuf_putn(buf, data, size);
    }
    return true;
}
