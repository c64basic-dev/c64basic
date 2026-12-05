#include <analysis.h>
#include <ast.h>
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <testing.h>
#include "test_analysis.h"


int main(int argc, char* argv[])
{
    init_testing("test_analysis", argc, argv);
    init_runtime(argc, argv);
    init_common();
    init_ast();
    init_parser();
    init_analysis();
    testing_add("init", test_init);
    testing_add("symbols", test_symbols);
    testing_add("cfg", test_cfg);
    testing_add("check", test_check);
    testing_add("gosub", test_gosub);
    testing_add("stack", test_stack);
    testing_add("integers", test_integers);
    return testing_go();
}
