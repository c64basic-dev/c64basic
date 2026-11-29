#include <ast.h>
#include <common.h>
#include <runtime.h>
#include <testing.h>
#include "test_ast.h"


int main(int argc, char* argv[])
{
    init_testing("test_ast", argc, argv);
    init_runtime(argc, argv);
    init_common();
    init_ast();
    testing_add("init", test_init);
    testing_add("debug", test_debug);
    return testing_go();
}
