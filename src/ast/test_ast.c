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
    testing_add("info", test_info);
    testing_add("debug", test_debug);
    testing_add("prog", test_prog);
    testing_add("resolve", test_resolve);
    testing_add("check", test_check);
    return testing_go();
}
