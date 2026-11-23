#include <runtime.h>
#include <testing.h>
#include "test_runtime.h"


int main(int argc, char* argv[])
{
    init_testing("test_runtime", argc, argv);
    init_runtime(argc, argv);
    testing_add("init", test_init);
    testing_add("util", test_util);
    testing_add("alloc", test_alloc);
    testing_add("char", test_char);
    testing_add("chars", test_chars);
    testing_add("fsys", test_fsys);
    testing_add("cmdline", test_cmdline);
    testing_add("error", test_error);
    testing_add("ostream", test_ostream);
    testing_add("unicode", test_unicode);
    testing_add("utf8", test_utf8);
    return testing_go();
}
