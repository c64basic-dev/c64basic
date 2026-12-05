#ifndef PARSER_PARSE_H
#define PARSER_PARSE_H

// Outside the parser module, <parser.h> is included instead of this header
#if !defined(PARSER_MODULE) && !defined(PARSER_H)
    #error "Outside the parser module, include <parser.h>, not <parser/...>"
#endif


#include <ast.h>
#include <common.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>


// Parse a line into a tree allocated from 'region', or self-contained if NULL
ast_line* parse_line(const char* source, mem_region* region);


// Parse all lines of 'text' and add them to ast.current with
// ast_prog_append(). Lines end with "\r\n", "\n" or "\r", and empty
// lines are skipped. Lines are allocated as for parse_line(), and get their
// line in 'text' as ast_line.text_line
void parse_lines(const char* text, mem_region* region);


// Whether 'text' is the name of a variable, without a type, as a program
// can write it: a letter, then letters and digits, with no keyword in it and
// no spaces, as "AR" or "ARGS", but not "TOTAL", which holds TO
bool parse_is_name(const char* text);


// Load a program as prog_load() finds it, and parse it into a new program,
// which becomes ast.current. Lines are allocated as for parse_line().
// Returns NULL if no file was found. ast.current must be NULL when it is
// called: the caller keeps or frees the program it had. After an error that
// goes on at common.on_error, the program parsed so far is in ast.current,
// and the handler frees it with ast_free_prog()
ast_prog* parse_prog(const file_spec* spec, char_range dir, mem_region* region);


#endif // PARSER_PARSE_H
