#include <runtime/bstring.h>
#include <runtime/init.h>
#include <runtime/pool.h>
#include <runtime/region.h>
#include <runtime/stats.h>
#include <runtime/util.h>
#include <stdbool.h>
#include <stddef.h>


// Block size of the permanent region, which is never released
#define PERMANENT_BLOCK_SIZE (64 * 1024)


// Global data
RT_STATIC runtime_globals runtime;


// Initialize library
RT_STATIC void init_runtime(int argc, char* argv[])
{
    if (argc > 0) {
        runtime.cmdline.argc    = (size_t)argc;
        runtime.cmdline.argv    = argv;
        runtime.cmdline.shift   = 1;
        runtime.cmdline.options = true;
    }
    region_init(&runtime.permanent, PERMANENT_BLOCK_SIZE);
    pool_init(&runtime.pool, &runtime.permanent);
    bstr_init();
    runtime.stats.begin = stats_now();
}
