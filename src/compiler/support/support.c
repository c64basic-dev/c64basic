// Run-time support for compiled programs: what the code that the compiler
// generates calls, besides the runtime library. The file is not compiled on
// its own: the build joins it to the runtime with amalgamate, and the
// compiler writes the result first in every program it generates, so all of
// it is static. Its names begin with rt_. The names the compiler generates
// begin with b_, which nothing here or in the runtime may use for a global
// name or a macro
#include <runtime.h>
#include <math.h>       // IWYU pragma: keep (for the generated code)
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>


// What is on the stack of FOR and GOSUB
typedef enum {
    rt_frame_for,
    rt_frame_gosub,
} rt_frame_kind;


// An entry of the stack of FOR and GOSUB. 'point' is where NEXT or RETURN
// goes on: a number that the dispatch of the generated code knows
typedef struct {
    rt_frame_kind   kind;
    int             point;
    floating*       var;    // FOR: the variable
    floating        limit;  // FOR: TO
    floating        step;   // FOR: STEP
} rt_frame;


// The state of a compiled program, besides its variables
typedef struct {
    rt_frame*   frames;     // The stack of FOR and GOSUB, innermost last
    size_t      count;
    size_t      cap;
    bool        stopwatch;  // --stopwatch: write the time used at the end
    int         argc;       // The arguments for the BASIC program, after
    char**      argv;       // the options of the runtime
} rt_globals;


RT_STATIC rt_globals rt;


// Start the program. Options first in the command line are for the
// runtime, up to the first argument that is not an option, or "--"; the
// rest is for the BASIC program. As in cmdline_option(), "-" alone is not an
// option. The options are those --help writes
RT_STATIC void rt_init(int argc, char* argv[])
{
    init_runtime(argc, argv);
    int arg = 1;
    while (arg < argc && argv[arg][0] == '-' && argv[arg][1]) {
        const char* option = argv[arg++];
        if (equals_zz(option, "--")) {
            break;
        } else if (equals_zz(option, "--stopwatch")) {
            rt.stopwatch = true;
        } else if (equals_zz(option, "--help")) {
            oprint(&std_output,
                   "Usage: $R [OPTION...] [--] [ARGS...]\n"
                   "A compiled BASIC program. Options for the runtime come first, and the\n"
                   "arguments for the program after them, or after \"--\".\n"
                   "\n"
                   "Options:\n"
                   "  --stopwatch                 Write the processor and wall time used at the end\n"
                   "  --help                      Write this help and stop\n", cmdline_ego());
            exit(EXIT_SUCCESS);
        } else {
            oprint(&std_error, "Bad option: $Z (see $R --help)\n", option, cmdline_ego());
            exit(EXIT_FAILURE);
        }
    }
    rt.argc = argc - arg;
    rt.argv = argv + arg;
}


// End the program normally; what main() returns
RT_STATIC int rt_end(void)
{
    print_finish(&std_output);
    if (rt.stopwatch) {
        timers spent = stats_since(runtime.stats.begin);
        fflush(stdout);
        fprintf(stderr, "Time: %.3f ms processor, %.3f ms wall\n", stats_ms(spent.cpu),
                stats_ms(spent.wall));
    }
    return EXIT_SUCCESS;
}


// Stop the program with an error in 'line'
NORETURN RT_STATIC void rt_error(line_number line, const char* message)
{
    print_finish(&std_output);
    fflush(stdout);
    oprint(&std_error, "Error in line $L: $Z\n", line, message);
    exit(EXIT_FAILURE);
}


// Push a frame on the stack and return it
// TODO: the stack grows without limit, as for GOSUB in a loop without
//       RETURN; in debug mode it is to be checked
static rt_frame* rt_push(rt_frame_kind kind, int point)
{
    if (rt.count == rt.cap) {
        rt.cap = rt.cap == 0 ? 64 : rt.cap * 2;
        rt.frames = (rt_frame*)xrealloc(rt.frames, alloc_mul(rt.cap, sizeof(rt_frame)));
    }
    rt_frame* frame = &rt.frames[rt.count++];
    frame->kind = kind;
    frame->point = point;
    frame->var = NULL;
    frame->limit = 0;
    frame->step = 0;
    return frame;
}


// FOR, after the variable has been given its first value. As on the C64, a
// FOR of the same variable after the innermost GOSUB is removed first,
// together with everything after it
RT_STATIC void rt_for(floating* var, floating limit, floating step, int point)
{
    for (size_t i = rt.count; i > 0 && rt.frames[i - 1].kind == rt_frame_for; --i) {
        if (rt.frames[i - 1].var == var) {
            rt.count = i - 1;
            break;
        }
    }
    rt_frame* frame = rt_push(rt_frame_for, point);
    frame->var = var;
    frame->limit = limit;
    frame->step = step;
}


// NEXT of 'var', or of the innermost FOR if NULL. FOR loops inside it are
// left. Returns where the loop goes on, or -1 when it is done, which is
// when the variable has passed the limit in the direction of the step, as
// on the C64: with STEP 0, when it equals the limit
RT_STATIC int rt_next(floating* var, line_number line)
{
    size_t i = rt.count;
    while (i > 0 && rt.frames[i - 1].kind == rt_frame_for) {
        if (!var || rt.frames[i - 1].var == var) {
            break;
        }
        --i;
    }
    if (i == 0 || rt.frames[i - 1].kind != rt_frame_for) {
        rt_error(line, "NEXT without FOR");
    }
    rt.count = i;
    rt_frame* frame = &rt.frames[i - 1];
    floating value = *frame->var += frame->step;
    int compared = (value > frame->limit) - (value < frame->limit);
    int sign = (frame->step > 0) - (frame->step < 0);
    if (compared == sign) {
        --rt.count;
        return -1;
    }
    return frame->point;
}


// GOSUB, which RETURN goes back to at 'point'
RT_STATIC void rt_gosub(int point)
{
    rt_push(rt_frame_gosub, point);
}


// RETURN: leave the FOR loops inside the subroutine, and go back to where
// the innermost GOSUB came from
RT_STATIC int rt_return(line_number line)
{
    while (rt.count > 0 && rt.frames[rt.count - 1].kind == rt_frame_for) {
        --rt.count;
    }
    if (rt.count == 0) {
        rt_error(line, "RETURN without GOSUB");
    }
    return rt.frames[--rt.count].point;
}


// CLR, besides setting the variables to 0, which the generated code does:
// the FOR and GOSUB stack is emptied, so NEXT and RETURN fail after it until
// a new FOR or GOSUB
// TODO: as on the C64, CLR also does RESTORE and closes the files, once READ
//       and files are supported; arrays and strings go too
RT_STATIC void rt_clr(void)
{
    rt.count = 0;
}


// CONT in a running program, which goes on with CONT itself, so the
// program never ends. What it has written is shown first, as it would
// otherwise stay in the buffer for ever
RT_STATIC void rt_cont(void)
{
    fflush(stdout);
}


// The number of ON in 'line': which of its line numbers to go to, counted
// from 1. As on the C64, the number is truncated and must be from 0 to 255;
// 0 and a number past the last line number go on after ON
RT_STATIC int rt_on(floating num, line_number line)
{
    if (!(num >= 0 && num < 256)) {
        print_finish(&std_output);
        fflush(stdout);
        oprint(&std_error, "Error in line $L: Illegal quantity: the number of ON is ", line);
        oputf(&std_error, num);
        oputz(&std_error, ", but must be from 0 to 255\n");
        exit(EXIT_FAILURE);
    }
    return (int)num;
}


// STOP in 'line'. The program ends after it, as after END, but first says
// where, as the C64 does with "BREAK IN"
RT_STATIC void rt_stop(line_number line)
{
    print_finish(&std_output);
    oprint(&std_output, "Break in line $L\n", line);
}


// SGN
RT_STATIC floating rt_sgn(floating num)
{
    return (floating)((num > 0) - (num < 0));
}
