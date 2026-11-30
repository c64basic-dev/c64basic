#include <common/cbuffer.h>
#include <common/init.h>
#include <common/message.h>
#include <runtime.h>


// Global data
common_globals common;


// Initialize library
void init_common(void)
{
    common.interactive = false;
    common.msg.out = &std_error;
    common.msg.warning_mode = msg_warnings_show;
    cbuf_init(&common.msg.text, 0);
}
