#include <runtime.h>
#include <common/init.h>


// Global data
common_globals common;


// Initialize library
void init_common(void)
{
    common.interactive = false;
}
