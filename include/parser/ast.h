#ifndef PARSER_AST_H
#define PARSER_AST_H

// Outside the parser module, <parser.h> is included instead of this header
#if !defined(PARSER_MODULE) && !defined(PARSER_H)
    #error "Outside the parser module, include <parser.h>, not <parser/...>"
#endif


#include <ast.h>
#include <common.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>



// For construction
void ast_start(const char* source, mem_region* region);


#endif // PARSER_AST_H
