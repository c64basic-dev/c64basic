#ifndef COMMON_MESSAGE_H
#define COMMON_MESSAGE_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include "cbuffer.h"
#include <runtime.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>


// Messages to the user are built in steps: msg_begin() starts one, msg_print()
// and the other msg_ functions add to it, and msg_report() writes it to
// common.msg.out. Only one message is built at a time. When
// common.interactive is set, the source line is already on the screen, so
// only '^' is written under it, and after an error it goes on with longjmp()
// to common.on_error. Otherwise the source line is written too, and an error
// ends the program


// Class of a message, least severe first
typedef enum {
    m_info,
    m_warning,
    m_error,
} msg_class;


// How warnings are reported
typedef enum {
    msg_warnings_show,
    msg_warnings_hide,
    msg_warnings_as_errors,
} msg_warning_mode;


// Globals used by message.c
typedef struct {
    ostream*         out;           // Where messages are written
    msg_warning_mode warning_mode;
    size_t           counts[m_error + 1];

    // The message being built
    bool             building;      // Between msg_begin() and msg_report()
    bool             hidden;        // Not to be reported
    msg_class        cls;
    bool             has_loc;
    location         loc;
    bool             has_source;
    char_buffer      source;        // Copy of the source line
    size_t           column;        // Offset in 'source'
    char_buffer      text;
    ostream          stream;        // Writes to 'text'
} msg_data;


// Building and reporting a message; 'loc' may be NULL
void msg_begin(msg_class cls, const location* loc);
void msg_print(const char* format, ...);
void msg_vprint(const char* format, va_list va);
void msg_source(const char* source, size_t column);   // Copies the line
ostream* msg_stream(void);
void msg_report(void);


// Report a whole message in one call, without source line, and without or
// with location. The errors do not return
void msg_info(const char* format, ...);
void msg_warning(const char* format, ...);
NORETURN void msg_error(const char* format, ...);
void msg_info_at(location loc, const char* format, ...);
void msg_warning_at(location loc, const char* format, ...);
NORETURN void msg_error_at(location loc, const char* format, ...);


#endif // COMMON_MESSAGE_H
