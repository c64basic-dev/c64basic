#ifndef COMPILER_CODEGEN_H
#define COMPILER_CODEGEN_H

// Outside the compiler module, <compiler.h> is included instead of this header
#if !defined(COMPILER_MODULE) && !defined(COMPILER_H)
    #error "Outside the compiler module, include <compiler.h>, not <compiler/...>"
#endif

#include <ast.h>
#include <common.h>
#include <runtime.h>


// A disk, as --disk gives it
typedef struct {
    const char* path;       // The directory or image, or NULL if the device
                            // has none
    bool        image;      // A .d64 image, not a directory
    bool        embed;      // ",embed": built into the program
    bool        read_only;  // ",ro", or an embedded disk without ",rw"
} disk_option;


// Where the generated code goes and how it refers to its sources. The
// prelude has #line directives into the runtime, so a program after it must
// set its own lines back with 'c_file'
typedef struct {
    const char* c_file;     // Name of the C file, for #line; NULL for none
    size_t      first_line; // The line in it where the code begins
    const char* bas_file;   // Name of the BASIC program, for #line into it
                            // at ast_line.text_line, as for debugging; NULL
                            // for none
    const disk_option* disks;   // The disk of each device from 8 to 15, as
                                // compile_options.disks; NULL for device 8
                                // as the working directory
    bool        debug;      // The checks of debug mode in the runtime, as
                            // for compile_options.debug
    const char* args;       // --args: the name of the variables of the
                            // arguments, NAME% and NAME$(), or NULL
    bool        args_given; // As compile_options.args_given
    // A program complex, for a program with LOAD: all its programs, the
    // program itself first, each with its file for #line as 'bas_file', or
    // NULL; and for each LOAD, the index of the program it loads. 'progs' is
    // NULL for a program without LOAD
    const ast_prog* const*  progs;
    size_t                  prog_count;
    const char* const*      bas_files;
    const ast_stmt* const*  loads;
    const size_t*           load_targets;
    size_t                  load_count;
    const unsigned char* roms[3];   // --roms: BASIC (8 KB), the KERNAL
                                    // (8 KB) and the character set (4 KB)
                                    // for the program, or NULL for ours
} codegen_options;


// Write the C code of 'prog' to the end of 'out', as 'options' say, or
// without #line if NULL. All analysis must have been
// run: resolve_lines(), collect_data(), resolve_variables() and build_cfg().
// Only the program itself is written: it must come after the prelude.
//
// The code is one main() with a label for every basic block that is jumped
// to; NEXT and RETURN go through a dispatch, a switch on the number of the
// block where they go on. Every name the compiler makes up begins with b_:
// b_f_NAME for a floating point variable, b_B<n> for the label of block n,
// as in dump_cfg(), so nothing else in the program may use names like that.
//
// What cannot be compiled yet is an error at the place in the program, as is
// a jump to a line that does not exist
void generate_c(char_buffer* out, const ast_prog* prog, const codegen_options* options);


// The prelude of every generated program: the runtime and the run-time
// support for compiled programs, joined into one text where everything is
// static
char_range compiler_prelude(void);


// Read the .d64 image 'path' into '*image', to be freed with
// d64_image_free(); NULL, or what is wrong, for a message
const char* codegen_read_image(const char* path, drive_image* image);


// Whether the LOAD 'stmt' loads data or machine code into the memory, as
// LOAD "NAME",8,1 does, not a program: it has a secondary address that is
// not a constant 0. The program goes on from its start, as on the C64
bool codegen_load_to_memory(const ast_stmt* stmt);


#endif // COMPILER_CODEGEN_H
