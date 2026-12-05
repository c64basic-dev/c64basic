#include <runtime/alloc.h>
#include <runtime/bstring.h>
#include <runtime/chars.h>
#include <runtime/init.h>
#include <runtime/input.h>
#include <runtime/istream.h>
#include <runtime/types.h>
#include <runtime/util.h>
#include <stdbool.h>
#include <stddef.h>


// The C64's codes for RETURN and DEL, which GET gives for the keys
#define INPUT_RETURN 13
#define INPUT_DEL    20


// Take a LF after a CR, if it has come
static void input_skip_lf(istream* in)
{
    if (istream_peek(in, istream_now) == '\n') {
        istream_get(in, istream_now);
    }
}


// Add 'ch' to the line
static void input_put(input_state* in, char ch)
{
    if (in->len + 1 >= in->cap) {
        in->cap = in->cap < 64 ? 64 : in->cap * 2;
        in->text = (char*)xrealloc(in->text, in->cap);
    }
    in->text[in->len++] = ch;
}


RT_STATIC bool input_read(istream* in)
{
    input_state* line = &runtime.input;
    line->len = 0;
    line->pos = 0;
    line->fresh = true;
    line->done = false;
    line->extra = false;
    int ch = istream_get(in, istream_line);
    if (ch == ISTREAM_END) {
        input_put(line, '\0');
        line->len = 0;
        return false;
    }
    while (ch != ISTREAM_END && ch != '\r' && !(in->keyboard && ch == '\n')) {
        input_put(line, (char)ch);
        ch = istream_get(in, istream_line);
    }
    if (in->keyboard) {
        if (ch == '\r') {
            input_skip_lf(in);
        }
        while (line->len > 0 && line->text[line->len - 1] == ' ') {
            --line->len;
        }
    }
    input_put(line, '\0');
    --line->len;
    return true;
}


// How many bytes follow 'lead' in UTF-8
static int input_continuations(int lead)
{
    return (lead & 0xE0) == 0xC0 ? 1 : (lead & 0xF0) == 0xE0 ? 2 : (lead & 0xF8) == 0xF0 ? 3 : 0;
}


RT_STATIC bool input_key(istream* in, bstring* key)
{
    *key = NULL;
    int ch = istream_get(in, istream_now);
    if (ch == ISTREAM_NONE) {
        return true;
    }
    if (ch == ISTREAM_END) {
        return false;
    }
    if (in->keyboard) {
        if (ch == '\r') {
            input_skip_lf(in);
        }
        if (ch == '\n' || ch == '\r') {
            ch = INPUT_RETURN;
        } else if (ch == 127 || ch == 8) {
            ch = INPUT_DEL;
        }
    }
    char bytes[4];
    size_t len = 0;
    bytes[len++] = (char)ch;
    for (int n = input_continuations(ch); n > 0; --n) {
        int next = istream_get(in, istream_wait);
        if (next < 0) {
            break;
        }
        bytes[len++] = (char)next;
    }
    *key = bstr_from_utf8_lenient(range_n(bytes, len));
    return true;
}


// Skip spaces in the line from 'pos'
static size_t input_skip_spaces(const input_state* in, size_t pos)
{
    while (pos < in->len && in->text[pos] == ' ') {
        ++pos;
    }
    return pos;
}


// 'text' without the spaces at its end
static char_range input_trim(char_range text)
{
    while (text.len > 0 && text.str[text.len - 1] == ' ') {
        --text.len;
    }
    return text;
}


// Take the next field into 'field', which is 'quoted' or not
static input_result input_take(char_range* field, bool* quoted)
{
    input_state* in = &runtime.input;
    if (in->done) {
        return input_more;
    }
    size_t pos = input_skip_spaces(in, in->pos);
    if (pos == in->len && !in->fresh) {
        in->pos = pos;
        in->done = true;
        in->extra = false;
        return input_more;
    }
    in->fresh = false;
    *quoted = pos < in->len && in->text[pos] == '"';
    if (*quoted) {
        size_t begin = pos + 1;
        size_t end = begin;
        while (end < in->len && in->text[end] != '"') {
            ++end;
        }
        *field = range_n(in->text + begin, end - begin);
        pos = input_skip_spaces(in, end < in->len ? end + 1 : end);
        if (pos < in->len && in->text[pos] != ',' && in->text[pos] != ':') {
            size_t after = pos;
            while (after < in->len && in->text[after] != ',' && in->text[after] != ':') {
                ++after;
            }
            in->problem = input_after_quote;
            in->bad = input_trim(range_n(in->text + pos, after - pos));
            return input_redo;
        }
    } else {
        size_t end = pos;
        while (end < in->len && in->text[end] != ',' && in->text[end] != ':') {
            ++end;
        }
        *field = range_n(in->text + pos, end - pos);
        pos = end;
    }
    in->end = pos;
    if (pos == in->len) {
        in->done = true;
        in->extra = false;
    } else if (in->text[pos] == ':') {
        in->done = true;
        in->extra = true;
    } else {
        ++pos;      // ','
    }
    in->pos = pos;
    return input_ok;
}


RT_STATIC input_result input_string(bstring* value)
{
    char_range field;
    bool quoted;
    input_result result = input_take(&field, &quoted);
    if (result == input_ok) {
        *value = bstr_from_utf8_lenient(field);
    }
    return result;
}


RT_STATIC input_result input_number(floating* value)
{
    char_range field;
    bool quoted;
    input_result result = input_take(&field, &quoted);
    if (result == input_ok && quoted) {
        runtime.input.problem = input_quoted_number;
        result = input_redo;
    } else if (result == input_ok && !text_val(field, value)) {
        runtime.input.problem = input_not_number;
        runtime.input.bad = input_trim(field);
        result = input_redo;
    }
    return result;
}


RT_STATIC bool input_extra(char_range* rest)
{
    const input_state* in = &runtime.input;
    *rest = range_n(in->text + in->end, in->len - in->end);
    return !in->done || in->extra;
}
