#ifndef COMPILER_COMPILE_H
#define COMPILER_COMPILE_H

// Outside the compiler module, <compiler.h> is included instead of this header
#if !defined(COMPILER_MODULE) && !defined(COMPILER_H)
    #error "Outside the compiler module, include <compiler.h>, not <compiler/...>"
#endif

#include <common.h>
#include <stdbool.h>


// The steps of compiling a BASIC program, as c64basicc and c64basic take
// them. Errors end the program


// The extension of programs on the host, and the default C compiler
#ifdef _WIN32
    #define PROGRAM_EXT ".exe"
    #define DEFAULT_CC  "cl"
#else
    #define PROGRAM_EXT ""
    #define DEFAULT_CC  "cc"
#endif


// How a program is compiled
typedef struct {
    const char* cc;         // The C compiler; NULL for DEFAULT_CC. One named
                            // cl or clang-cl gets the options of Microsoft's
                            // compiler
    bool        debug;      // -g: debug information, and #line into the
                            // BASIC program, unless it was loaded from a
                            // .prg file; otherwise optimized
    bool        save_temps; // -save-temps: keep the generated C program
    const char* disks[8];   // --disk: the directory that is each device from
                            // 8 to 15, or NULL; if all are NULL, device 8 is
                            // the working directory, "."
} compile_options;


// Take the argument of --disk, DEVICE=PATH, into 'options'. A device is 8
// to 15, and a path a directory; a .d64 image is not supported yet
void compile_disk_option(compile_options* options, const char* arg);


// Load the BASIC program NAME, found as by LOAD, as ast.current, and run all
// analysis with warnings
void compile_load(const char* name);


// Set 'out' to the default name of what is made from ast.current: the name of
// its file without directory and extension, followed by 'suffix'. It is in
// the working directory
void compile_default_name(char_buffer* out, const char* suffix);


// The name of the C program to make 'exe_path' from: 'exe_path' without the
// extension of programs on the host, if any, followed by ".c"
void compile_c_name(char_buffer* out, const char* exe_path);


// Write ast.current as a C program to 'c_path': the prelude, then the code
void compile_write_c(const char* c_path, const compile_options* options);


// Compile the C program 'c_path' with the C compiler to the program
// 'exe_path'. It is removed afterwards, unless options->save_temps, or the C
// compiler fails
void compile_c(const char* c_path, const char* exe_path, const compile_options* options);


#endif // COMPILER_COMPILE_H
