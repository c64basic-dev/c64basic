#ifndef RUNTIME_SYSTEM_H
#define RUNTIME_SYSTEM_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "util.h"


// The system around a program, for SYSTEM and ENV$ (etc/system.txt): the
// only place in the runtime that runs a command or reads the environment


// Run 'command', UTF-8, in the shell of the system, sh or cmd.exe, as
// system() of C does, and wait for it to end. Gives its exit status, 0 to
// 255, or 255 if it could not be run or did not end by itself, such as when
// a signal stopped it
RT_EXTERN int system_run(const char* command);


// The value of the variable 'name' of the environment, or NULL if it has
// none. Valid until the environment changes
RT_EXTERN const char* system_env(const char* name);


#endif // RUNTIME_SYSTEM_H
