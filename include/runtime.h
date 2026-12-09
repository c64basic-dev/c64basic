#ifndef RUNTIME_H
#define RUNTIME_H

// Gathers the public headers for users of the runtime. The runtime itself
// includes the headers it needs one by one
#ifdef RUNTIME_LIBRARY
    #error "<runtime.h> is not for use inside the runtime library"
#endif


// IWYU pragma: begin_exports
#include "runtime/alloc.h"
#include "runtime/bstring.h"
#include "runtime/char.h"
#include "runtime/chars.h"
#include "runtime/clock.h"
#include "runtime/cpu.h"
#include "runtime/cmdline.h"
#include "runtime/disk.h"
#include "runtime/drive.h"
#include "runtime/error.h"
#include "runtime/filespec.h"
#include "runtime/fsys.h"
#include "runtime/init.h"
#include "runtime/input.h"
#include "runtime/istream.h"
#include "runtime/keyboard.h"
#include "runtime/memory.h"
#include "runtime/ostream.h"
#include "runtime/petscii.h"
#include "runtime/pool.h"
#include "runtime/print.h"
#include "runtime/region.h"
#include "runtime/rnd.h"
#include "runtime/screen.h"
#include "runtime/stats.h"
#include "runtime/system.h"
#include "runtime/terminal.h"
#include "runtime/types.h"
#include "runtime/unicode.h"
#include "runtime/utf8.h"
#include "runtime/util.h"
// IWYU pragma: end_exports


#endif // RUNTIME_H
