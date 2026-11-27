#include <common/alloc.h>
#include <common/init.h>


// Block size of the permanent region, which is never released
#define PERMANENT_BLOCK_SIZE (64 * 1024)


common_globals common;


// Initialize library
void init_common(void)
{
    region_init(&common.permanent, PERMANENT_BLOCK_SIZE);
}
