#include <compiler/codegen.h>
#include <runtime.h>
#include "prelude.h"


// The prelude, as the build embeds it
char_range compiler_prelude(void)
{
    return range_n((const char*)prelude.data, prelude.size);
}
