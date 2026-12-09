#ifndef COMPILER_COMPILE_H
#define COMPILER_COMPILE_H

// Outside the compiler module, <compiler.h> is included instead of this header
#if !defined(COMPILER_MODULE) && !defined(COMPILER_H)
    #error "Outside the compiler module, include <compiler.h>, not <compiler/...>"
#endif

#include <common.h>
#include <stdbool.h>
#include <compiler/codegen.h>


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
    bool        debug;      // -g: debug information, #line into the BASIC
                            // program, unless it was loaded from a .prg
                            // file, and the checks of debug mode in the
                            // runtime; otherwise optimized
    bool        save_temps; // -save-temps: keep the generated C program
    disk_option disks[8];   // --disk: the disk of each device from 8 to 15;
                            // if none has one, device 8 is the working
                            // directory, "."
    const char* args;       // --args: the name of the variables that get
                            // the arguments of the program, by default
                            // "AR"; NULL with --no-args
    bool        args_given; // --args was given, so a program that cannot
                            // have them is an error, not a warning
    bool        optimize;   // Use what the analysis finds; not with -O0,
                            // which keeps every check, for comparing
    const char* roms;       // --roms: the directory of basic.rom,
                            // kernal.rom and chargen.rom, or NULL
} compile_options;


// Take the argument of --disk, DEVICE:PATH{,MODE}, into 'options'. A device
// is 8 to 15, a path a directory, and the modes "embed", "ro" and "rw", as
// etc/disk.txt tells; a .d64 image is not supported yet
void compile_disk_option(compile_options* options, const char* arg);


// The options as they are when none is given
void compile_default_options(compile_options* options);


// Take --args, with 'arg' the name after '=', or NULL for the default, AR,
// into 'options'. The name must be one a program can write
void compile_args_option(compile_options* options, const char* arg);


// Load the BASIC program NAME, found as by LOAD, as ast.current, and run all
// analysis with warnings, also for GOSUB that can grow the stack. So too for
// the programs it loads with LOAD, and they load, each once, which make up
// its program complex, see etc/filenames.txt. A LOAD must have a constant
// name, which is looked up in the directory of the program that has it.
// Without 'optimize', the analyses for optimizing are left out: the code
// generator then knows nothing of integers or of the stack, so it keeps
// every check, every frame and the dispatch, see etc/optimizing.txt
void compile_load(const char* name, bool optimize);


// Free the programs that compile_load() loaded, ast.current with them
void compile_unload(void);


// Set 'out' to the default name of what is made from ast.current: the name of
// its file without directory and extension, followed by 'suffix'. It is in
// the working directory
void compile_default_name(char_buffer* out, const char* suffix);


// Where to make a program that is run once and then removed, as by
// c64basic and c64basicc -run: 'exe_path' is set to the name of ast.current
// in a new directory of its own in the temporary directory, set in 'dir', so
// runs at the same time, or a working directory that cannot be written, do
// not matter. With 'save_temps' it is NAME.tmp in the working directory, to
// be kept, and 'dir' is empty
void compile_temp_names(char_buffer* dir, char_buffer* exe_path, bool save_temps);


// Remove what compile_temp_names() made, unless 'save_temps': the program
// 'exe_path' and its directory 'dir'
void compile_remove_temp(const char* dir, const char* exe_path, bool save_temps);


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
