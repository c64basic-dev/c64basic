#include <runtime/clock.h>
#include <runtime/init.h>
#include <runtime/input.h>
#include <runtime/keyboard.h>
#include <runtime/memory.h>
#include <runtime/pool.h>
#include <runtime/region.h>
#include <runtime/rnd.h>
#include <runtime/screen.h>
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
    runtime.stats.begin = stats_now();
    rnd_init();
    clock_init();
    runtime.keyboard.terminal = -1;
    runtime.keyboard.held = 64;
    memory_init();
    screen_init();
}
