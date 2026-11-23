#include <runtime/init.h>
#include <stdbool.h>
#include <stddef.h>


// Global data
runtime_globals runtime;


// Initialize library
void init_runtime(int argc, char* argv[])
{
    if (argc > 0) {
        runtime.cmdline.argc    = (size_t)argc;
        runtime.cmdline.argv    = argv;
        runtime.cmdline.shift   = 1;
        runtime.cmdline.options = true;
    }
}
