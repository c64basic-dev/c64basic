#ifndef PARSER_PARSE_H
#define PARSER_PARSE_H

// Outside the parser module, <parser.h> is included instead of this header
#if !defined(PARSER_MODULE) && !defined(PARSER_H)
    #error "Outside the parser module, include <parser.h>, not <parser/...>"
#endif


#include "ast.h"
#include <common.h>
#include <runtime.h>
#include <stddef.h>


// Parse a line into a tree allocated from 'region', or self-contained if NULL
ast_line* parse_line(const char* source, mem_region* region);


// Parse all lines of 'text' and add them to ast.current with
// ast_program_append(). Lines end with "\r\n", "\n" or "\r", and empty
// lines are skipped. Lines are allocated as for parse_line()
void parse_lines(const char* text, mem_region* region);


// Load a program as load_basic() finds it, and parse it into a new program,
// which becomes ast.current. Lines are allocated as for parse_line().
// Returns NULL if no file was found
ast_program* parse_program(const file_spec* spec, char_range dir, mem_region* region);


#endif // PARSER_PARSE_H
