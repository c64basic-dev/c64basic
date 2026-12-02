#ifndef COMMON_MESSAGE_H
#define COMMON_MESSAGE_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include "cbuffer.h"
#include "init.h"
#include <runtime.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>


// Messages to the user are built in steps: msg_begin() starts one, msg_print()
// and the other msg_ functions add to it, and msg_report() writes it to
// common.msg.out. Only one message is built at a time. When
// common.interactive is set, the line given by msg_source() is the one just
// typed, which is already on the screen, so only '^' is written under it, and
// after an error it goes on with longjmp() to common.on_error. A line given by
// msg_prog_line() is a line of the program, which is usually not on the
// screen, so it is written as when not interactive. When not interactive, the
// source line is always written, and an error ends the program.
//
// Catching errors: common.on_error points to the jmp_buf of the innermost
// handler, or is NULL. A handler saves the one outside it and puts it back
// on both paths, after the if/else, so it is not forgotten on one of them:
//
//     jmp_buf* outer = common.on_error;
//     jmp_buf here;
//     common.on_error = &here;
//     if (setjmp(here) == 0) {
//         ...     // Code that may report an error
//     } else {
//         ...     // An error was reported
//     }
//     common.on_error = outer;
//
// To pass an error on, put 'outer' back and longjmp() to it. Rules:
// - No return out of the code that may report an error, as that skips
//   putting 'outer' back.
// - A local variable changed after setjmp() and used after an error must be
//   volatile; its value is indeterminate otherwise.
// - longjmp() leaves the functions in between without cleaning up. Whatever
//   they allocate must be reachable from the handler, so it can release or
//   reuse it: a buffer in the module's globals, or a region the handler
//   frees.
//   Anything else is leaked. Files opened with io_open() are closed by the
//   io functions before an error is reported




// Building and reporting a message; 'loc' may be NULL
void msg_begin(msg_class cls, const location* loc);
void msg_print(const char* format, ...);
void msg_vprint(const char* format, va_list va);
void msg_source(const char* source, size_t column);   // Copies the line
void msg_prog_line(const char* source, size_t column);
ostream* msg_stream(void);
void msg_report(void);


// Write messages to the end of 'buf' instead of common.msg.out until
// msg_release(), mainly for tests. Calls cannot be nested. An error that ends
// the program is written to common.msg.out as well, so it is seen
void msg_capture(char_buffer* buf);
void msg_release(void);


// Report a whole message in one call, without source line, and without or
// with location. The errors do not return
void msg_info(const char* format, ...);
void msg_warning(const char* format, ...);
NORETURN void msg_error(const char* format, ...);
void msg_info_at(location loc, const char* format, ...);
void msg_warning_at(location loc, const char* format, ...);
NORETURN void msg_error_at(location loc, const char* format, ...);


#endif // COMMON_MESSAGE_H
