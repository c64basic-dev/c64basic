#ifndef PARSER_H
#define PARSER_H

// Gathers the public headers for users of the parser library. The parser
// library itself includes the headers it needs one by one
#ifdef PARSER_LIBRARY
    #error "<parser.h> is not for use inside the parser library"
#endif


// IWYU pragma: begin_exports
#include "parser/ast.h"
#include "parser/error.h"
#include "parser/init.h"
#include "parser/lex.h"
#include "parser/token.h"
#include "parser/parse.h"
// IWYU pragma: end_exports


#endif // PARSER_H
