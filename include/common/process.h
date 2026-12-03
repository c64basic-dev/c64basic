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
// TODO: cmd.exe expands %NAME% even inside quotes; such arguments are not
//       protected yet
void process_quote(char_buffer* out, const char* arg);


// Run the program argv[0] with the arguments that follow, up to a NULL, and
// wait for it to end. A program without a directory is looked up as the
// shell does. Returns its exit status, or -1 if the shell could not be run
// or did not end normally. A program the shell cannot find, or that is
// killed by a signal, gets an exit status from the shell: 127, or 128 plus
// the number of the signal
int process_run(const char* const argv[]);


#endif // COMMON_PROCESS_H
