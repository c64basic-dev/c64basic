#ifndef PARSER_PARSE_H
#define PARSER_PARSE_H


#include "common/alloc.h"
#include "runtime/ostream.h"
#include "parser/ast.h"
#include "parser/parse.h"
#include <stddef.h>


ast_line* parse_line(const char* line);


#endif // PARSER_PARSE_H
