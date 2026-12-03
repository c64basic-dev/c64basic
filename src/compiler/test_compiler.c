#include <analysis.h>
#include <ast.h>
#include <common.h>
#include <compiler.h>
#include <parser.h>
#include <runtime.h>
#include <testing.h>
#include "test_compiler.h"


int main(int argc, char* argv[])
{
    init_testing("test_compiler", argc, argv);
    init_runtime(argc, argv);
    init_common();
    init_ast();
    init_parser();
    init_analysis();
    init_compiler();
    testing_add("init", test_init);
    testing_add("codegen", test_codegen);
    return testing_go();
}
