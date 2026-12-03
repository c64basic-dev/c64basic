#ifndef COMMON_H
#define COMMON_H

// Gathers the public headers for users of the common library. The common
// library itself includes the headers it needs one by one
#ifdef COMMON_LIBRARY
    #error "<common.h> is not for use inside the common library"
#endif


// IWYU pragma: begin_exports
#include "common/cbuffer.h"
#include "common/char.h"
#include "common/chars.h"
#include "common/cmdline.h"
#include "common/filename.h"
#include "common/init.h"
#include "common/io.h"
#include "common/message.h"
#include "common/petscii.h"
#include "common/process.h"
#include "common/prog.h"
#include "common/symtab.h"
#include "common/ustring.h"
// IWYU pragma: end_exports


#endif // COMMON_H
