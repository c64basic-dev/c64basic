#include <common/cbuffer.h>
#include <common/init.h>
#include <runtime.h>


// Global data
common_globals common;


// Initialize library
void init_common(void)
{
    common.interactive = false;
    common.on_error = NULL;
    common.msg.out = &std_error;
    common.msg.saved_out = NULL;
    common.msg.warning_mode = msg_warnings_show;
    cbuf_init(&common.msg.text, 0);
    cbuf_init(&common.msg.source, 0);
    common.petscii.charset = petscii_upper_graphics;
    common.petscii.lower_names = false;
    common.ustr.slots = NULL;
    common.ustr.capacity = 0;
    common.ustr.count = 0;
    cbuf_init(&common.fspec.tried, 0);
    cbuf_init(&common.program.contents, 0);
}
