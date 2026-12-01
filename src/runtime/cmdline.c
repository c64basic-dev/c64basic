#include <runtime/chars.h>
#include <runtime/cmdline.h>
#include <runtime/fsys.h>
#include <runtime/init.h>
#include <runtime/util.h>
#include <stddef.h>


// Get name under which this program was called (including directory)
RT_STATIC char_range cmdline_ego(void)
{
    if (runtime.cmdline.ego.len == 0) {
        if (runtime.cmdline.argc) {
            const char* begin = filename_begin(runtime.cmdline.argv[0]);
            runtime.cmdline.ego = program_name(begin);
        }
        if (runtime.cmdline.ego.len == 0) {
            runtime.cmdline.ego = range_z("c64basic");
        }
    }
    return runtime.cmdline.ego;
}
