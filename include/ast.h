#ifndef AST_H
#define AST_H

// Gathers the public headers for users of the ast library. The ast
// library itself includes the headers it needs one by one
#ifdef AST_LIBRARY
    #error "<ast.h> is not for use inside the ast library"
#endif


// IWYU pragma: begin_exports
#include "ast/check.h"
#include "ast/debug.h"
#include "ast/expr.h"
#include "ast/info.h"
#include "ast/init.h"
#include "ast/line.h"
#include "ast/prog.h"
#include "ast/resolve.h"
#include "ast/stmt.h"
#include "ast/types.h"
// IWYU pragma: end_exports


#endif // AST_H
