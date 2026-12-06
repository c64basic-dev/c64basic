// txt2html - make a manual of HTML pages from plain text files
//
// Usage: txt2html [-o <dir>] [-t <title>] [--] <file>...
//        txt2html --help
//
// Each <file> is a chapter, in the order given. The output is a page with
// the table of contents, index.html, and a page for each chapter, named as
// the file with .html for .txt, all in <dir>, which must exist. Every page
// links to the contents and to the chapters before and after it, as the
// manuals of GNU do.
//
// The text needs only a few conventions, which are those of plain text
// anyway:
//
//     Title of the chapter            The first line, underlined with '='
//     ====================
//
//     A section                       A line underlined with '-'
//     ---------
//
//     A paragraph starts at the left margin, and is one or more lines that
//     all do, up to an empty line. It is set as a paragraph, so the lines
//     flow again.
//
//         Anything else, such as an example, a list, or a paragraph that
//         is indented or has lines that are, is set as it is written, in
//         a fixed font.
//
// A name of one of the files, such as limits.txt or etc/limits.txt, becomes
// a link to its chapter, and so does an address that starts with http:// or
// https://. An underline of another length than its line is reported, but
// the page is still made.
//
// Nothing is written until every file has been read. The files are taken to
// be in UTF-8, which is copied through.

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


// A line of a file, without its line end
typedef struct {
    const char* text;
    size_t      length;
} line;


// What a line is, once the headings are found
typedef enum {
    l_text,         // A line of a paragraph or of a block set as written
    l_blank,        // An empty line, or only spaces
    l_title,        // The title of the chapter
    l_section,      // The title of a section
    l_underline,    // The underline of a title
} line_kind;


// A chapter: its file, the name of its page, its lines and their kinds
typedef struct {
    const char* path;
    char*       base;       // The name of the file without directory or .txt
    char*       data;
    line*       lines;
    line_kind*  kinds;
    size_t      count;
    size_t      title;      // Index of the title line
} chapter;


static chapter*     chapters      = NULL;
static size_t       chapter_count = 0;
static const char*  out_dir       = ".";
static const char*  manual_title  = "Manual";
static int          warnings      = 0;


// Report an error and stop
static void fail(const char* format, ...)
{
    fputs("txt2html: ", stderr);
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
    exit(EXIT_FAILURE);
}


// Report a problem in line 'n', counted from 0, of 'c', and go on
static void warn(const chapter* c, size_t n, const char* format, ...)
{
    fprintf(stderr, "%s:%zu: warning: ", c->path, n + 1);
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    fputc('\n', stderr);
    ++warnings;
}


// Like realloc(), but fails instead of returning NULL
static void* reallocate(void* ptr, size_t size)
{
    void* result = realloc(ptr, size ? size : 1);
    if (result == NULL) {
        fail("Out of memory");
    }
    return result;
}


static char* copy_string(const char* str, size_t length)
{
    char* copy = (char*)reallocate(NULL, length + 1);
    memcpy(copy, str, length);
    copy[length] = '\0';
    return copy;
}


static bool equals(const char* str1, const char* str2)
{
    return strcmp(str1, str2) == 0;
}


//-----------------------------------------------------------------------------
//  Reading
//-----------------------------------------------------------------------------

// The whole of the file 'path', with a NUL after it
static char* read_file(const char* path, size_t* size)
{
    FILE* fp = fopen(path, "rb");
    if (!fp) {
        fail("Cannot open %s", path);
    }
    char*  data = NULL;
    size_t used = 0;
    size_t cap  = 0;
    for (;;) {
        if (cap - used < 4096) {
            cap = cap ? cap * 2 : 65536;
            data = (char*)reallocate(data, cap + 1);
        }
        size_t got = fread(data + used, 1, cap - used, fp);
        used += got;
        if (got == 0) {
            break;
        }
    }
    if (ferror(fp)) {
        fail("Cannot read %s", path);
    }
    fclose(fp);
    data[used] = '\0';
    *size = used;
    return data;
}


// The name of the file 'path' without its directory and without .txt
static char* base_of(const char* path)
{
    const char* start = path;
    for (const char* p = path; *p; ++p) {
        if (*p == '/' || *p == '\\') {
            start = p + 1;
        }
    }
    size_t length = strlen(start);
    if (length > 4 && equals(start + length - 4, ".txt")) {
        length -= 4;
    }
    return copy_string(start, length);
}


static bool is_blank(const line* l)
{
    for (size_t i = 0; i < l->length; ++i) {
        if (l->text[i] != ' ' && l->text[i] != '\t') {
            return false;
        }
    }
    return true;
}


// Whether 'l' is three or more of 'ch' and nothing else
static bool is_underline(const line* l, char ch)
{
    if (l->length < 3) {
        return false;
    }
    for (size_t i = 0; i < l->length; ++i) {
        if (l->text[i] != ch) {
            return false;
        }
    }
    return true;
}


// The number of characters in 'l', counting each in UTF-8 once
static size_t width_of(const line* l)
{
    size_t width = 0;
    for (size_t i = 0; i < l->length; ++i) {
        if (((unsigned char)l->text[i] & 0xC0) != 0x80) {
            ++width;
        }
    }
    return width;
}


// Read the file of 'c', split it into lines and find the headings
static void read_chapter(chapter* c)
{
    size_t size = 0;
    c->data = read_file(c->path, &size);
    c->base = base_of(c->path);
    size_t cap = 0;
    const char* p = c->data;
    const char* end = c->data + size;
    while (p < end) {
        const char* start = p;
        while (p < end && *p != '\n' && *p != '\r') {
            ++p;
        }
        if (c->count == cap) {
            cap = cap ? cap * 2 : 256;
            c->lines = (line*)reallocate(c->lines, cap * sizeof(line));
        }
        size_t length = (size_t)(p - start);
        while (length > 0 && start[length - 1] == ' ') {
            --length;   // Spaces at the end
        }
        c->lines[c->count].text = start;
        c->lines[c->count].length = length;
        ++c->count;
        if (p < end && *p == '\r') {
            ++p;
        }
        if (p < end && *p == '\n') {
            ++p;
        }
    }
    c->kinds = (line_kind*)reallocate(NULL, (c->count + 1) * sizeof(line_kind));
    for (size_t i = 0; i < c->count; ++i) {
        c->kinds[i] = is_blank(&c->lines[i]) ? l_blank : l_text;
    }
    if (c->count < 2 || !is_underline(&c->lines[1], '=')) {
        fail("%s: the first line must be the title, underlined with '='", c->path);
    }
    c->title = 0;
    c->kinds[0] = l_title;
    c->kinds[1] = l_underline;
    for (size_t i = 2; i + 1 < c->count; ++i) {
        const line* l = &c->lines[i];
        const line* under = &c->lines[i + 1];
        if (c->kinds[i] != l_text || !is_underline(under, '-') || l->text[0] == ' ') {
            continue;
        }
        c->kinds[i] = l_section;
        c->kinds[i + 1] = l_underline;
        if (width_of(under) != width_of(l)) {
            warn(c, i + 1, "the underline is not as long as the title above it");
        }
        ++i;
    }
    if (width_of(&c->lines[1]) != width_of(&c->lines[0])) {
        warn(c, 1, "the underline is not as long as the title above it");
    }
}


//-----------------------------------------------------------------------------
//  Writing
//-----------------------------------------------------------------------------

// The chapter whose file is named 'name', 'length' characters, which may
// have a directory, or NULL
static const chapter* chapter_named(const char* name, size_t length)
{
    for (size_t i = 0; i < chapter_count; ++i) {
        const char* base = chapters[i].base;
        size_t      n    = strlen(base);
        if (length == n + 4 && memcmp(name, base, n) == 0 && memcmp(name + n, ".txt", 4) == 0) {
            return &chapters[i];
        }
    }
    return NULL;
}


static void put_escaped(FILE* fp, const char* text, size_t length)
{
    for (size_t i = 0; i < length; ++i) {
        switch (text[i]) {
            case '<':  fputs("&lt;", fp);   break;
            case '>':  fputs("&gt;", fp);   break;
            case '&':  fputs("&amp;", fp);  break;
            case '"':  fputs("&quot;", fp); break;
            default:   fputc(text[i], fp);  break;
        }
    }
}


static bool is_name_char(char ch)
{
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')
        || ch == '_' || ch == '-';
}


// The length of an address at 'text' that ends before 'end', or 0
static size_t address_at(const char* text, const char* end)
{
    size_t prefix = 0;
    if ((size_t)(end - text) > 8 && memcmp(text, "https://", 8) == 0) {
        prefix = 8;
    } else if ((size_t)(end - text) > 7 && memcmp(text, "http://", 7) == 0) {
        prefix = 7;
    } else {
        return 0;
    }
    const char* p = text + prefix;
    while (p < end && *p != ' ' && *p != '"' && *p != '<' && *p != '>' && *p != ')') {
        ++p;
    }
    // A full stop or comma after an address ends the sentence
    while (p > text + prefix && (p[-1] == '.' || p[-1] == ',')) {
        --p;
    }
    return (size_t)(p - text);
}


// 'text' with links to chapters and addresses
static void put_text(FILE* fp, const char* text, size_t length)
{
    const char* end = text + length;
    const char* p = text;
    while (p < end) {
        size_t address = (p == text || !is_name_char(p[-1])) ? address_at(p, end) : 0;
        if (address > 0) {
            fputs("<a href=\"", fp);
            put_escaped(fp, p, address);
            fputs("\">", fp);
            put_escaped(fp, p, address);
            fputs("</a>", fp);
            p += address;
            continue;
        }
        // A name of a file, possibly with a directory, as etc/limits.txt
        if (p == text || !is_name_char(p[-1])) {
            const char* q = p;
            const char* name = p;
            while (q < end && (is_name_char(*q) || *q == '/' || *q == '.')) {
                if (*q == '/') {
                    name = q + 1;
                }
                ++q;
            }
            while (q > name && q[-1] == '.') {
                --q;    // A full stop after the name
            }
            const chapter* c = chapter_named(name, (size_t)(q - name));
            if (c) {
                fprintf(fp, "<a href=\"%s.html\">", c->base);
                put_escaped(fp, p, (size_t)(q - p));
                fputs("</a>", fp);
                p = q;
                continue;
            }
        }
        put_escaped(fp, p, 1);
        ++p;
    }
}


static void put_head(FILE* fp, const char* title)
{
    fputs("<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n"
          "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
          "<title>", fp);
    put_escaped(fp, title, strlen(title));
    fputs("</title>\n<style>\n"
          "body { max-width: 50em; margin: 1em auto; padding: 0 1em; line-height: 1.4;"
          " font-family: sans-serif; }\n"
          "pre { background: #f4f4f4; padding: 0.5em; overflow-x: auto; }\n"
          "nav { font-size: 90%; }\n"
          "ol { list-style: none; padding-left: 1.5em; }\n"
          "dl { display: grid; grid-template-columns: max-content auto; gap: 0 1em; }\n"
          "dt { font-weight: bold; margin-top: 1em; }\n"
          "dd { margin: 0; }\n"
          "dd > p { margin: 1em 0 0 0; }\n"
          "</style>\n</head>\n<body>\n", fp);
}


// The links to the contents and to the chapters before and after 'index',
// or SIZE_MAX for the contents
static void put_nav(FILE* fp, size_t index)
{
    fputs("<nav>", fp);
    if (index != SIZE_MAX) {
        fputs("<a href=\"index.html\">Contents</a>", fp);
        if (index > 0) {
            fprintf(fp, " | Previous: <a href=\"%s.html\">", chapters[index - 1].base);
            const line* t = &chapters[index - 1].lines[chapters[index - 1].title];
            put_escaped(fp, t->text, t->length);
            fputs("</a>", fp);
        }
    }
    size_t next = index == SIZE_MAX ? 0 : index + 1;
    if (next < chapter_count) {
        fprintf(fp, "%sNext: <a href=\"%s.html\">", index == SIZE_MAX ? "" : " | ",
                chapters[next].base);
        const line* t = &chapters[next].lines[chapters[next].title];
        put_escaped(fp, t->text, t->length);
        fputs("</a>", fp);
    }
    fputs("</nav>\n", fp);
}


static FILE* open_page(const char* name)
{
    size_t length = strlen(out_dir) + strlen(name) + 2;
    char*  path = (char*)reallocate(NULL, length);
    snprintf(path, length, "%s/%s", out_dir, name);
    FILE* fp = fopen(path, "w");
    if (!fp) {
        fail("Cannot create %s", path);
    }
    free(path);
    return fp;
}


static void close_page(FILE* fp, const char* name)
{
    fputs("</body>\n</html>\n", fp);
    if (ferror(fp) | fclose(fp)) {
        fail("Cannot write %s/%s", out_dir, name);
    }
}


// Whether the lines from 'first' up to 'end' are a paragraph: all start at
// the left margin, and none as an item of a list
static bool is_paragraph(const chapter* c, size_t first, size_t end)
{
    for (size_t i = first; i < end; ++i) {
        const line* l = &c->lines[i];
        if (l->text[0] == ' ' || l->text[0] == '\t'
                || (l->length > 1 && (l->text[0] == '-' || l->text[0] == '*') && l->text[1] == ' ')) {
            return false;
        }
    }
    return true;
}


static size_t indent_of(const line* l)
{
    size_t n = 0;
    while (n < l->length && l->text[n] == ' ') {
        ++n;
    }
    return n;
}


// The lines from 'first' up to 'end' as written, without their first
// 'indent' characters, which are spaces
static void put_pre(FILE* fp, const chapter* c, size_t first, size_t end, size_t indent)
{
    fputs("<pre>", fp);
    for (size_t i = first; i < end; ++i) {
        if (i > first) {
            fputc('\n', fp);
        }
        const line* l = &c->lines[i];
        if (l->length > indent) {
            put_text(fp, l->text + indent, l->length - indent);
        }
    }
    fputs("</pre>\n", fp);
}


// The length of a label at the start of 'l', such as "Means:" or
// "Settled:", a word of up to 12 letters and digits and a colon followed by
// a space, or 0
static size_t label_of(const line* l)
{
    size_t n = 0;
    while (n < l->length && n <= 12 && (is_name_char(l->text[n]) && l->text[n] != '-'
                                        && l->text[n] != '_')) {
        ++n;
    }
    if (n == 0 || n > 12 || n + 1 >= l->length || l->text[n] != ':' || l->text[n + 1] != ' ') {
        return 0;
    }
    return n + 1;
}


// Lines from 'first' up to 'end', with spaces at their start left out,
// flowing as one text
static void put_flowing(FILE* fp, const chapter* c, size_t first, size_t end, size_t skip)
{
    for (size_t i = first; i < end; ++i) {
        const line* l = &c->lines[i];
        size_t start = i == first ? skip : indent_of(l);
        if (i > first) {
            fputc('\n', fp);
        }
        put_text(fp, l->text + start, l->length - start);
    }
}


// Whether the lines from 'first' up to 'end' are labelled items, as
//
//     C64:  At most 255 characters.
//     Here: Any length, and may contain
//           any character.
//
// a line with a label at the left margin starts an item, and the lines
// after it are indented. At least one item must have such a line, or there
// must be more than one item; a paragraph that starts with a label is not
// such
static bool is_labelled(const chapter* c, size_t first, size_t end)
{
    if (label_of(&c->lines[first]) == 0) {
        return false;
    }
    size_t labels = 0;
    for (size_t i = first; i < end; ++i) {
        const line* l = &c->lines[i];
        if (l->text[0] != ' ') {
            if (label_of(l) == 0) {
                return false;
            }
            ++labels;
        }
    }
    return labels > 1 || end - first > 1;
}


// The column where the text of the item in line 'n' starts, after its
// label and the spaces after it
static size_t hang_of(const line* l)
{
    size_t n = label_of(l);
    while (n < l->length && l->text[n] == ' ') {
        ++n;
    }
    return n;
}


// Labelled items from 'first' up to 'end' as a list of terms and their
// descriptions, of which the last is left open, so that what follows can
// go on in it
static void put_labelled(FILE* fp, const chapter* c, size_t first, size_t end)
{
    fputs("<dl>\n", fp);
    size_t i = first;
    while (i < end) {
        size_t item = i + 1;
        while (item < end && c->lines[item].text[0] == ' ') {
            ++item;
        }
        if (i > first) {
            fputs("</dd>\n", fp);
        }
        fputs("<dt>", fp);
        put_escaped(fp, c->lines[i].text, label_of(&c->lines[i]));
        fputs("</dt>\n<dd><p>", fp);
        put_flowing(fp, c, i, item, hang_of(&c->lines[i]));
        fputs("</p>\n", fp);
        i = item;
    }
}


// The lines from 'first' up to 'end', which are text, as a paragraph or as
// written
static void put_block(FILE* fp, const chapter* c, size_t first, size_t end)
{
    if (is_paragraph(c, first, end)) {
        // A label at its start, as "Settled:", stands out
        size_t label = label_of(&c->lines[first]);
        fputs("<p>", fp);
        if (label > 0) {
            fputs("<b>", fp);
            put_escaped(fp, c->lines[first].text, label);
            fputs("</b>", fp);
        }
        put_flowing(fp, c, first, end, label);
        fputs("</p>\n", fp);
        return;
    }
    // As written, without the indentation that all the lines have
    size_t indent = SIZE_MAX;
    for (size_t i = first; i < end; ++i) {
        if (c->kinds[i] == l_text) {
            size_t n = indent_of(&c->lines[i]);
            indent = n < indent ? n : indent;
        }
    }
    put_pre(fp, c, first, end, indent);
}


static void write_chapter(size_t index)
{
    const chapter* c = &chapters[index];
    size_t length = strlen(c->base) + 6;
    char*  name = (char*)reallocate(NULL, length);
    snprintf(name, length, "%s.html", c->base);
    const line* t = &c->lines[c->title];
    char* title = copy_string(t->text, t->length);
    FILE* fp = open_page(name);
    put_head(fp, title);
    put_nav(fp, index);
    fprintf(fp, "<h1>%zu. ", index + 1);
    put_escaped(fp, t->text, t->length);
    fputs("</h1>\n", fp);
    size_t section = 0;
    size_t i = 2;
    while (i < c->count) {
        if (c->kinds[i] == l_blank || c->kinds[i] == l_underline) {
            ++i;
            continue;
        }
        if (c->kinds[i] == l_section) {
            ++section;
            fprintf(fp, "<h2 id=\"s%zu\">%zu.%zu ", section, index + 1, section);
            put_escaped(fp, c->lines[i].text, c->lines[i].length);
            fputs("</h2>\n", fp);
            ++i;
            continue;
        }
        size_t end = i;
        while (end < c->count && c->kinds[end] == l_text) {
            ++end;
        }
        if (is_labelled(c, i, end)) {
            put_labelled(fp, c, i, end);
            // Indented blocks after it, at least as far as its last item,
            // go on in that item
            size_t last = end - 1;
            while (c->lines[last].text[0] == ' ') {
                --last;
            }
            size_t hang = hang_of(&c->lines[last]);
            i = end;
            for (;;) {
                size_t next = i;
                while (next < c->count && c->kinds[next] == l_blank) {
                    ++next;
                }
                if (next >= c->count || c->kinds[next] != l_text) {
                    break;
                }
                size_t stop = next;
                bool   flowing = true;
                bool   inside = true;
                while (stop < c->count && c->kinds[stop] == l_text) {
                    size_t indent = indent_of(&c->lines[stop]);
                    inside = inside && indent >= hang;
                    flowing = flowing && indent == hang;
                    ++stop;
                }
                if (!inside) {
                    break;
                }
                if (flowing) {
                    fputs("<p>", fp);
                    put_flowing(fp, c, next, stop, hang);
                    fputs("</p>\n", fp);
                } else {
                    put_pre(fp, c, next, stop, hang);
                }
                i = stop;
            }
            fputs("</dd>\n</dl>\n", fp);
            continue;
        }
        // An indented block may have empty lines in it: they belong to it
        // if the block goes on, indented, after them
        if (!is_paragraph(c, i, end)) {
            for (;;) {
                size_t next = end;
                while (next < c->count && c->kinds[next] == l_blank) {
                    ++next;
                }
                if (next == end || next >= c->count || c->kinds[next] != l_text
                        || c->lines[next].text[0] != ' ') {
                    break;
                }
                size_t stop = next;
                while (stop < c->count && c->kinds[stop] == l_text) {
                    ++stop;
                }
                if (is_paragraph(c, next, stop) || c->lines[i].text[0] != ' ') {
                    break;
                }
                end = stop;
            }
        }
        put_block(fp, c, i, end);
        i = end;
    }
    put_nav(fp, index);
    close_page(fp, name);
    free(title);
    free(name);
}


static void write_contents(void)
{
    FILE* fp = open_page("index.html");
    put_head(fp, manual_title);
    fputs("<h1>", fp);
    put_escaped(fp, manual_title, strlen(manual_title));
    fputs("</h1>\n<h2>Contents</h2>\n<ol>\n", fp);
    for (size_t k = 0; k < chapter_count; ++k) {
        const chapter* c = &chapters[k];
        const line* t = &c->lines[c->title];
        fprintf(fp, "<li>%zu <a href=\"%s.html\">", k + 1, c->base);
        put_escaped(fp, t->text, t->length);
        fputs("</a>", fp);
        size_t section = 0;
        for (size_t i = 0; i < c->count; ++i) {
            if (c->kinds[i] != l_section) {
                continue;
            }
            fputs(section == 0 ? "\n<ol>\n" : "", fp);
            ++section;
            fprintf(fp, "<li>%zu.%zu <a href=\"%s.html#s%zu\">", k + 1, section, c->base,
                    section);
            put_escaped(fp, c->lines[i].text, c->lines[i].length);
            fputs("</a></li>\n", fp);
        }
        fputs(section > 0 ? "</ol>\n</li>\n" : "</li>\n", fp);
    }
    fputs("</ol>\n", fp);
    put_nav(fp, SIZE_MAX);
    close_page(fp, "index.html");
}


//-----------------------------------------------------------------------------
//  The program
//-----------------------------------------------------------------------------

static void help(void)
{
    fputs("Usage: txt2html [-o <dir>] [-t <title>] [--] <file>...\n"
          "       txt2html --help\n"
          "\n"
          "Make a manual of HTML pages from plain text files, one chapter for each\n"
          "file, in the order given: index.html with the contents, and a page for\n"
          "each file, named as it with .html for .txt.\n"
          "\n"
          "  -o <dir>    Write the pages in <dir>, which must exist; the default is .\n"
          "  -t <title>  The title of the manual; the default is \"Manual\"\n"
          "  --help      Write this help and stop\n"
          "\n"
          "A file starts with its title, underlined with '='. A line underlined\n"
          "with '-' is a section. Lines that all start at the left margin, up to an\n"
          "empty line, are a paragraph; anything else, such as an example indented\n"
          "by a few spaces, is set as written. The name of another of the files,\n"
          "such as notes.txt, becomes a link to it, as does an http:// or https://\n"
          "address.\n", stdout);
}


int main(int argc, char** argv)
{
    int i = 1;
    for (; i < argc && argv[i][0] == '-'; ++i) {
        const char* opt = argv[i];
        if (equals(opt, "--")) {
            ++i;
            break;
        } else if (equals(opt, "--help")) {
            help();
            return EXIT_SUCCESS;
        } else if (equals(opt, "-o") && i + 1 < argc) {
            out_dir = argv[++i];
        } else if (equals(opt, "-t") && i + 1 < argc) {
            manual_title = argv[++i];
        } else {
            fail("Bad option: %s (see txt2html --help)", opt);
        }
    }
    if (i == argc) {
        fail("No input files (see txt2html --help)");
    }
    chapter_count = (size_t)(argc - i);
    chapters = (chapter*)reallocate(NULL, chapter_count * sizeof(chapter));
    memset(chapters, 0, chapter_count * sizeof(chapter));
    for (size_t k = 0; k < chapter_count; ++k) {
        chapters[k].path = argv[i + (int)k];
        read_chapter(&chapters[k]);
        for (size_t j = 0; j < k; ++j) {
            if (equals(chapters[j].base, chapters[k].base)) {
                fail("%s and %s would both be %s.html", chapters[j].path, chapters[k].path,
                     chapters[k].base);
            }
        }
    }
    write_contents();
    for (size_t k = 0; k < chapter_count; ++k) {
        write_chapter(k);
    }
    for (size_t k = 0; k < chapter_count; ++k) {
        free(chapters[k].data);
        free(chapters[k].base);
        free(chapters[k].lines);
        free(chapters[k].kinds);
    }
    free(chapters);
    return EXIT_SUCCESS;
}
