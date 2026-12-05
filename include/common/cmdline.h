#ifndef COMMON_CMDLINE_H
#define COMMON_CMDLINE_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include "cbuffer.h"
#include <stdbool.h>


// Command line parsing
bool cmdline_more(void);
bool cmdline_option(void);
const char* cmdline_shift(void);
size_t cmdline_rest(char_buffer* buf);


// An option that a program takes, as cmdline_take() finds it and
// cmdline_help() describes it. Options of one letter are written with one
// '-', others with two, except those that the C compiler has with one, as
// -save-temps
typedef struct {
    const char* name;       // As it is written: "-o", "--cc", "-save-temps"
    const char* other;      // Another way to write it, or NULL: "--save-temps"
    const char* arg;        // Name of its argument, NULL if it has none; in
                            // brackets, "[NAME]", if it may be left out,
                            // when it can only be given after '='
    const char* help;       // What it does, in one line
} cmdline_opt;


// The command line of a program, for --help and errors
typedef struct {
    const char*         usage;  // Arguments after the name of the program,
                                // eg. "[OPTION...] NAME"
    const char*         about;  // What the program does, lines ending in '\n'
    const cmdline_opt*  opts;
    size_t              count;
} cmdline_spec;


// Take the next argument, which cmdline_option() has found to be an option,
// and find it in 'spec'. Returns its index there, and sets '*arg' to its
// argument if it has one: the next argument, or after '=' in an option that
// begins with "--"; an argument that may be left out only after '=', and
// NULL without it. "--help" is always known: it writes cmdline_help() to
// standard output and ends the program. An unknown option or a missing
// argument is an error
size_t cmdline_take(const cmdline_spec* spec, const char** arg);


// Write the help of a program with 'spec' to 'out': the usage, what it does
// and its options, --help included
void cmdline_help(char_buffer* out, const cmdline_spec* spec);


// The command line is not as 'spec' says: an error that shows the usage
void cmdline_bad(const cmdline_spec* spec);


#endif // COMMON_CMDLINE_H
