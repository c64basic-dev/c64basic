#include <ast.h>
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>


// Renumber a BASIC program: its lines get the numbers FIRST, FIRST+STEP and
// so on, and every line number in it that refers to a line gets the new
// number of that line. The text is otherwise kept as it is, spaces and all.
// The line numbers are found as the C64 finds them: after GOTO, GO TO,
// GOSUB, THEN, RUN and LIST, up to the end of the statement, so the lists
// of ON ... GOTO are found too. LIST takes a range rather than lines, so a
// number of it that is no line becomes that of the first line after it, or
// the last line before it at the end of the range


enum { opt_o };

static const cmdline_opt opts[] = {
    { "-o", NULL, "FILE", "Write the program to FILE, which may be NAME, not to stdout" },
};

static const cmdline_spec spec = {
    "[OPTION...] NAME [FIRST [STEP]]",
    "Renumber the BASIC program NAME, found as by LOAD, and write it as text. The\n"
    "lines get the numbers FIRST, FIRST+STEP and so on, by default 10, 20 and so\n"
    "on, and GOTO, GOSUB, THEN, ON, RUN and LIST the new numbers of their lines.\n"
    "If one of them refers to no line, the program is not written.\n",
    opts, elements(opts)
};


// The C64 takes line numbers up to this
#define C64_MAX_LINE 63999


// A whole number of the command line, 'what' it is
static line_number number_arg(const char* text, const char* what)
{
    line_number value = 0;
    if (dec_to_uint64(&value, range_z(text)) != dec_ok || value >= NO_LINE_NUMBER) {
        msg_error("$Z is not a line number: $Z", what, text);
    }
    return value;
}


// The index in 'prog' of the first line with a number from 'lineno', the
// number of lines if none
static size_t first_from(const ast_prog* prog, line_number lineno)
{
    size_t lo = 0;
    size_t hi = prog->lines.count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (prog->lines.items[mid]->lineno < lineno) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo;
}


// The new numbers of the lines: 'first' + 'step' * index
typedef struct {
    const ast_prog* prog;
    line_number     first;
    line_number     step;
    const char*     file;
    size_t          missing;    // References to no line
} renumbering;


static line_number new_number(const renumbering* r, size_t index)
{
    return r->first + r->step * (line_number)index;
}


// The new number for the line number 'lineno' at 'column' of the line
// 'line'. 'in_list' if it is of LIST, where 'is_end' is the end of the range
static line_number renumbered(renumbering* r, const ast_line* line, size_t column,
                              line_number lineno, bool in_list, bool is_end)
{
    const ast_prog* prog = r->prog;
    size_t count = prog->lines.count;
    size_t index = first_from(prog, lineno);
    if (index < count && prog->lines.items[index]->lineno == lineno) {
        return new_number(r, index);
    }
    if (in_list) {
        // The range keeps the lines it has: from the first line after the
        // number, to the last line before it
        if (!is_end) {
            return new_number(r, index);
        }
        if (index > 0) {
            return new_number(r, index - 1);
        }
        if (r->first > 0) {
            return r->first - 1;
        }
    }
    location loc = { r->file, line->lineno };
    msg_begin(msg_class_warning, &loc);
    msg_prog_line(line->source, column);
    msg_print("There is no line $L", lineno);
    msg_report();
    ++r->missing;
    return lineno;
}


// Put 'line' renumbered to 'out', with the new number 'lineno'
static void renumber_line(renumbering* r, char_buffer* out, const ast_line* line,
                          line_number lineno)
{
    const char* gap = line->source;
    bool in_list = false;
    bool after_minus = false;
    bool first = true;
    lex_start(line->source);
    lex_next();
    while (parser.lex.tag != t_eol) {
        cbuf_putn(out, gap, (size_t)(parser.lex.text.str - gap));
        token_tag tag = parser.lex.tag;
        if (tag == t_line_number) {
            line_number number = lineno;
            if (!first) {
                line_number old = 0;
                (void)dec_to_uint64(&old, cbuf_getr(&parser.lex.no_spaces));
                size_t column = (size_t)(parser.lex.text.str - line->source);
                number = renumbered(r, line, column, old, in_list, after_minus);
            }
            ostream stream;
            cbuf_ostream(&stream, out);
            oputl(&stream, number);
        } else {
            cbuf_putn(out, parser.lex.text.str, parser.lex.text.len);
        }
        if (tag == t_LIST) {
            in_list = true;
        } else if (tag == t_colon) {
            in_list = false;
        }
        after_minus = tag == t_minus;
        first = false;
        gap = parser.lex.text.str + parser.lex.text.len;
        lex_next();
    }
    // What is after the last token, up to the end of the line
    const char* end = gap;
    while (*end && *end != '\n' && *end != '\r') {
        ++end;
    }
    cbuf_putn(out, gap, (size_t)(end - gap));
    cbuf_putc(out, '\n');
}


// Renumber a program as 'spec' says
int main(int argc, char* argv[])
{
    init_runtime(argc, argv);
    init_common();
    init_ast();
    init_parser();

    const char* output = NULL;
    while (cmdline_option()) {
        const char* arg = NULL;
        switch (cmdline_take(&spec, &arg)) {
            case opt_o: output = arg; break;
            default:    break;
        }
    }
    if (!cmdline_more()) {
        cmdline_bad(&spec);
    }
    const char* name = cmdline_shift();
    line_number first = cmdline_more() ? number_arg(cmdline_shift(), "FIRST") : 10;
    line_number step = cmdline_more() ? number_arg(cmdline_shift(), "STEP") : 10;
    if (cmdline_more()) {
        cmdline_bad(&spec);
    }
    if (step == 0) {
        msg_error("STEP must not be 0");
    }

    file_spec fspec;
    fspec_result result = fspec_parse(&fspec, range_z(name));
    if (result != fspec_ok) {
        msg_error("$Z: $Z", name, fspec_problem(result));
    }
    if (!parse_prog(&fspec, range_z(""), NULL)) {
        msg_error("Program not found: $Z", name);
    }
    const ast_prog* prog = ast.current;
    size_t count = prog->lines.count;
    for (size_t i = 0; i < count; ++i) {
        if (prog->lines.items[i]->lineno == NO_LINE_NUMBER) {
            msg_error("$Z has a line without a line number", name);
        }
    }

    // The last new number must be a line number
    if (count > 0 && (NO_LINE_NUMBER - 1 - first) / step < (line_number)(count - 1)) {
        msg_error("The line numbers would be too high");
    }
    renumbering r = { prog, first, step, prog->open_path ? prog->open_path->text.str : name, 0 };
    if (count > 0 && new_number(&r, count - 1) > C64_MAX_LINE) {
        msg_warning("The line numbers go above $L, which the C64 does not take", (line_number)C64_MAX_LINE);
    }

    char_buffer out;
    cbuf_init(&out, 0);
    for (size_t i = 0; i < count; ++i) {
        renumber_line(&r, &out, prog->lines.items[i], new_number(&r, i));
    }
    if (r.missing > 0) {
        msg_error("Not renumbered: $N references to lines that do not exist", r.missing);
    }

    if (output) {
        io_file file;
        io_open(&file, output, io_write_text);
        char_range text = cbuf_getr(&out);
        io_write(&file, text.str, text.len);
        io_close(&file);
    } else {
        char_range text = cbuf_getr(&out);
        fwrite(text.str, 1, text.len, stdout);
    }
    cbuf_free(&out);
    ast_free_prog(ast.current);
    ast.current = NULL;
    return EXIT_SUCCESS;
}
