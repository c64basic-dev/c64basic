#include <common.h>
#include <runtime.h>
#include <testing.h>
#include "test_common.h"


// Name of temporary file: next to the test driver, so it ends up in out/
void make_temp_path(char_buffer* path, const char* test_name)
{
    cbuf_init(path, 0);
    if (runtime.cmdline.argc && runtime.cmdline.argv[0]) {
        cbuf_putz(path, runtime.cmdline.argv[0]);
    } else {
        cbuf_putz(path, "test_common");
    }
    cbuf_putz(path, ".");
    cbuf_putz(path, test_name);
    cbuf_putz(path, ".tmp");
}


int main(int argc, char* argv[])
{
    init_testing("test_common", argc, argv);
    init_runtime(argc, argv);
    init_common();
    testing_add("cbuffer", test_cbuffer);
    testing_add("char", test_char);
    testing_add("chars", test_chars);
    testing_add("cmdline", test_cmdline);
    testing_add("filename", test_filename);
    testing_add("io", test_io);
    testing_add("message", test_message);
    testing_add("petscii", test_petscii);
    testing_add("process", test_process);
    testing_add("prog", test_prog);
    testing_add("symtab", test_symtab);
    testing_add("ustring", test_ustring);
    return testing_go();
}
