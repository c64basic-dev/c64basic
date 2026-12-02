#include <ast.h>
#include <common.h>
#include <parser.h>
#include <runtime.h>
#include <testing.h>
#include "test_parser.h"


int main(int argc, char* argv[])
{
    init_testing("test_parser", argc, argv);
    init_runtime(argc, argv);
    init_common();
    init_ast();
    init_parser();
    testing_add("init", test_init);
    testing_add("lex", test_lex);
    testing_add("parse", test_parse);
    return testing_go();
}
