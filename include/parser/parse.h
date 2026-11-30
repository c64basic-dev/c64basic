#ifndef PARSER_PARSE_H
#define PARSER_PARSE_H

// Outside the parser module, <parser.h> is included instead of this header
#if !defined(PARSER_MODULE) && !defined(PARSER_H)
    #error "Outside the parser module, include <parser.h>, not <parser/...>"
#endif


#include "ast.h"
#include <runtime.h>
#include <stddef.h>


// Parse a line into a tree allocated from 'region', or self-contained if NULL
ast_line* parse_line(const char* source, mem_region* region);


#endif // PARSER_PARSE_H
