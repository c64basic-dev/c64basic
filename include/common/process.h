#ifndef COMMON_PROCESS_H
#define COMMON_PROCESS_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include "cbuffer.h"


// Running other programs, as the compiler runs the C compiler. The command is
// given to the shell with system(), each argument quoted as the shell of the
// host needs it: the POSIX shell, or cmd.exe on Windows


// Add 'arg' to the end of 'out', quoted so the shell passes it on unchanged
// NOTE: cmd.exe expands %NAME% even inside quotes; such arguments are not
//       protected, as Windows is not tested on its own
void process_quote(char_buffer* out, const char* arg);


// Run the program argv[0] with the arguments that follow, up to a NULL, and
// wait for it to end. A program without a directory is looked up as the
// shell does. Returns its exit status, or -1 if the shell could not be run.
// A program the shell cannot find gets 127 from the shell, and one killed by
// a signal 128 plus the number of the signal, as the shell tells it. Ctrl-C
// while it runs stops only the program, not the caller, which goes on after
// it: system() sees to that on POSIX, and a handler of the console on
// Windows
int process_run(const char* const argv[]);


#endif // COMMON_PROCESS_H
