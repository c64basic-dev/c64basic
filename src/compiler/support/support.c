// Run-time support for compiled programs: what the code that the compiler
// generates calls, besides the runtime library. The file is not compiled on
// its own: the build joins it to the runtime with amalgamate, and the
// compiler writes the result first in every program it generates, so all of
// it is static. Its names begin with rt_. The names the compiler generates
// begin with b_, which nothing here or in the runtime may use for a global
// name or a macro
#include <runtime.h>
#include <limits.h>
#include <math.h>       // IWYU pragma: keep (also for the generated code)
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>


// A function the C compiler should not copy into its callers: the slow
// way of one whose fast way should be copied, so that stays small
#if defined(_MSC_VER)
    #define RT_NOINLINE __declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
    #define RT_NOINLINE __attribute__((noinline))
#else
    #define RT_NOINLINE
#endif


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
    void*           var;    // FOR: the variable, a floating or an integer
    bool            integer;// FOR: the variable is an integer
    bool            whole;  // FOR: so are TO and STEP, and NEXT is exact
    floating        limit;  // FOR: TO
    floating        step;   // FOR: STEP
    integer         ilimit; // FOR: TO, if whole
    integer         istep;  // FOR: STEP, if whole
} rt_frame;


// An item of DATA, as READ takes it: its text, with control codes in
// braces translated, its value if it can be read into a numeric variable,
// and the line of its DATA
typedef struct {
    const char*     text;
    size_t          len;
    bool            is_number;
    floating        number;
    line_number     line;
} rt_data_item;


// A line of the program, as LIST shows it after its number
typedef struct {
    line_number     line;
    const char*     text;
} rt_listed;


// The program for SAVE and VERIFY: its lines as LIST shows them, and the
// program as the C64 saves it, if every character is in PETSCII
typedef struct {
    const rt_listed*    lines;
    size_t              count;
    const char*         prg;        // NULL if a character is not in PETSCII,
    size_t              prg_len;    // in 'bad_line'
    line_number         bad_line;
} rt_program;


// A logical file of OPEN: whether it is open, and its device and secondary
// address. The file number is its index in rt_globals.files
typedef struct {
    bool            open;
    int             device;
    int             secondary;
} rt_file;


// The devices there are: the keyboard, the screen and the printer, which is
// standard output too
#define RT_KEYBOARD 0
#define RT_SCREEN   3
#define RT_PRINTER  4


// The state of a compiled program, besides its variables
typedef struct {
    rt_frame*   frames;     // The stack of FOR and GOSUB, innermost last
    size_t      count;
    size_t      cap;
    size_t      most;       // The most frames on the stack, which only
                            // debug mode sets; 0 for no limit
    bool        stopwatch;  // --stopwatch: write the time used at the end
    const rt_data_item* data;   // All items of DATA, in the order READ
    size_t      data_count;     // takes them, and the next one
    size_t      data_next;
    bool        input_over; // INPUT has ended, see rt_input()
    rt_file     files[256]; // The logical files of OPEN, by number
    int         cmd;        // The file of CMD, or -1
    rt_file*    printing;   // The file of PRINT#, until it is done
    int         argc;       // The arguments for the BASIC program, after
    char**      argv;       // the options of the runtime
} rt_globals;


RT_STATIC rt_globals rt;


// Where INPUT# and GET# read from: the keyboard, or a channel of a disk
RT_STATIC istream* rt_in = &std_input;


// Where PRINT writes: the screen, or the file of CMD or PRINT#
RT_STATIC ostream* rt_out = &std_output;


// Start the program. Options first in the command line are for the
// runtime, up to the first argument that is not an option, or "--"; the
// rest is for the BASIC program. As in cmdline_option(), "-" alone is not an
// option. The options are those --help writes
RT_STATIC void rt_init(int argc, char* argv[])
{
    rt.cmd = -1;
    init_runtime(argc, argv);
    int arg = 1;
    while (arg < argc && argv[arg][0] == '-' && argv[arg][1]) {
        const char* option = argv[arg++];
        if (equals_zz(option, "--")) {
            break;
        } else if (equals_zz(option, "--stopwatch")) {
            rt.stopwatch = true;
        } else if (equals_zz(option, "--keep-case")) {
            runtime.keyboard.keep_case = true;
        } else if (equals_zz(option, "--help")) {
            oprint(&std_output,
                   "Usage: $R [OPTION...] [--] [ARGS...]\n"
                   "A compiled BASIC program. Options for the runtime come first, and the\n"
                   "arguments for the program after them, or after \"--\".\n"
                   "\n"
                   "Options:\n"
                   "  --keep-case                 Keep a to z typed in a terminal as they are; by\n"
                   "                              default they become A to Z, as on the C64\n"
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


// Stop the program with an error in 'line', written by oprint() with
// 'format' and what follows it
NORETURN static void rt_fail(line_number line, const char* format, ...)
{
    print_finish(&std_output);
    fflush(stdout);
    oprint(&std_error, "Error in line $L: ", line);
    va_list va;
    va_start(va, format);
    oprint_va(&std_error, format, va);
    va_end(va);
    oputc(&std_error, '\n');
    exit(EXIT_FAILURE);
}


// 'num' as an integer for 'what' in 'line'. As on the C64 it is rounded
// down, as by INT, but the integer has 64 bits, not 16, so only a number
// outside of that is an error
static integer rt_whole(floating num, line_number line, const char* what)
{
    floating whole = floor(num);
    if (!(whole >= -9223372036854775808.0 && whole < 9223372036854775808.0)) {
        rt_fail(line, "Illegal quantity: $F is too large for $Z", num, what);
    }
    return (integer)whole;
}


// 'a' divided by 'b', rounded down, as INT(A/B) of whole numbers, which
// the analysis has found within 2^53, with 'b' not 0. C rounds towards 0
RT_STATIC integer rt_floor_div(integer a, integer b)
{
    integer q = a / b;
    return a % b != 0 && (a < 0) != (b < 0) ? q - 1 : q;
}


// A number assigned to an integer variable in 'line', see rt_whole()
RT_STATIC integer rt_integer(floating num, line_number line)
{
    return rt_whole(num, line, "an integer variable");
}


// The most FOR and GOSUB on the stack at once in debug mode: far more than
// the C64 allows, about 24 GOSUB, but a program that goes on past it is
// almost certainly calling GOSUB without RETURN, see etc/limits.txt
#define RT_DEBUG_STACK 1000


// Debug mode, -g: the checks the runtime makes only then
RT_STATIC void rt_debug(void)
{
    rt.most = RT_DEBUG_STACK;
}


// Push a frame on the stack for FOR or GOSUB in 'line', and return it. The
// stack grows as needed; in debug mode it has a limit
static rt_frame* rt_push(rt_frame_kind kind, int point, line_number line)
{
    if (rt.count == rt.most && rt.most > 0) {
        rt_fail(line, "Out of memory: more than $N FOR and GOSUB at once, which is the most "
                "-g allows", rt.most);
    }
    if (rt.count == rt.cap) {
        rt.cap = rt.cap == 0 ? 64 : rt.cap * 2;
        rt.frames = (rt_frame*)xrealloc(rt.frames, alloc_mul(rt.cap, sizeof(rt_frame)));
    }
    rt_frame* frame = &rt.frames[rt.count++];
    frame->kind = kind;
    frame->point = point;
    frame->var = NULL;
    frame->integer = false;
    frame->limit = 0;
    frame->step = 0;
    return frame;
}


// FOR, after the variable has been given its first value. As on the C64, a
// FOR of the same variable after the innermost GOSUB is removed first,
// together with everything after it. 'line' is that of FOR
static void rt_for_any(void* var, bool integer, floating limit, floating step, int point,
                       line_number line)
{
    for (size_t i = rt.count; i > 0 && rt.frames[i - 1].kind == rt_frame_for; --i) {
        if (rt.frames[i - 1].var == var) {
            rt.count = i - 1;
            break;
        }
    }
    rt_frame* frame = rt_push(rt_frame_for, point, line);
    frame->var = var;
    frame->integer = integer;
    frame->limit = limit;
    frame->step = step;
    frame->whole = false;
}


RT_STATIC void rt_for(floating* var, floating limit, floating step, int point,
                      line_number line)
{
    rt_for_any(var, false, limit, step, point, line);
}


// FOR of an integer variable, which the C64 does not allow; NEXT stores the
// variable plus the step as LET does, rounded down
RT_STATIC void rt_for_int(integer* var, floating limit, floating step, int point,
                          line_number line)
{
    rt_for_any(var, true, limit, step, point, line);
}


// FOR of a variable that, as the analysis found, only holds whole numbers
// within bounds, with a whole limit and step, so NEXT adds in integers, and
// cannot overflow: rt_for_int() without its checks
RT_STATIC void rt_for_whole(integer* var, integer limit, integer step, int point,
                            line_number line)
{
    rt_for_any(var, true, (floating)limit, (floating)step, point, line);
    rt_frame* frame = &rt.frames[rt.count - 1];
    frame->whole = true;
    frame->ilimit = limit;
    frame->istep = step;
}


// NEXT of a FOR whose frame is static, which the generated code keeps: the
// variable 'value' plus 'step', checked as rt_next() does
RT_STATIC floating rt_step(floating value, floating step, line_number line)
{
    floating sum = value + step;
    if (isinf(sum)) {
        rt_fail(line, "Overflow: NEXT adds the step $F to $F", step, value);
    }
    return sum;
}


// Whether the loop of NEXT goes on: the variable 'value' has not passed the
// limit in the direction of the step, as in rt_next()
RT_STATIC bool rt_goes_on(floating value, floating limit, floating step)
{
    int compared = (value > limit) - (value < limit);
    int sign = (step > 0) - (step < 0);
    return compared != sign;
}


// NEXT of 'var', or of the innermost FOR if NULL. FOR loops inside it are
// left. Returns where the loop goes on, or -1 when it is done, which is
// when the variable has passed the limit in the direction of the step, as
// on the C64: with STEP 0, when it equals the limit
RT_STATIC int rt_next(const void* var, line_number line)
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
    if (frame->whole) {
        integer whole = *(integer*)frame->var + frame->istep;
        *(integer*)frame->var = whole;
        int compared = (whole > frame->ilimit) - (whole < frame->ilimit);
        int sign = (frame->istep > 0) - (frame->istep < 0);
        if (compared == sign) {
            --rt.count;
            return -1;
        }
        return frame->point;
    }
    floating old = frame->integer ? (floating)*(integer*)frame->var : *(floating*)frame->var;
    floating value = old + frame->step;
    if (isinf(value)) {
        rt_fail(line, "Overflow: NEXT adds the step $F to $F", frame->step, old);
    }
    if (frame->integer) {
        integer whole = rt_integer(value, line);
        *(integer*)frame->var = whole;
        value = (floating)whole;
    } else {
        *(floating*)frame->var = value;
    }
    int compared = (value > frame->limit) - (value < frame->limit);
    int sign = (frame->step > 0) - (frame->step < 0);
    if (compared == sign) {
        --rt.count;
        return -1;
    }
    return frame->point;
}


// GOSUB in 'line', which RETURN goes back to at 'point'
RT_STATIC void rt_gosub(int point, line_number line)
{
    rt_push(rt_frame_gosub, point, line);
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


// CLR, besides setting the variables to 0 and emptying the arrays and
// strings, which the generated code does: the FOR and GOSUB stack is
// emptied, so NEXT and RETURN fail after it until a new FOR or GOSUB, and
// READ starts again at the first item of DATA. As on the C64, the files are
// closed
RT_STATIC void rt_clr(void)
{
    rt.count = 0;
    rt.data_next = 0;
    for (size_t i = 0; i < 256; ++i) {
        rt.files[i].open = false;
    }
    rt.cmd = -1;
    rt_out = &std_output;
    disk_close_all();
}


// The items of DATA of the program, given at its start
RT_STATIC void rt_data(const rt_data_item* items, size_t count)
{
    rt.data = items;
    rt.data_count = count;
    rt.data_next = 0;
}


// LIST: the lines of the program from line 'from' to line 'to'. As on the
// C64, each begins with a new line, so the first one is never written after
// what is already on the line. The program ends after it
RT_STATIC void rt_list(const rt_listed* lines, size_t count, line_number from, line_number to)
{
    for (size_t i = 0; i < count && lines[i].line <= to; ++i) {
        if (lines[i].line >= from) {
            print_newline(&std_output);
            oprint(&std_output, "$L $Z", lines[i].line, lines[i].text);
        }
    }
}


// LOAD in a program: the program it loads starts at its first line, which
// sets its DATA for READ, with the variables and the open files kept. As on
// the C64, the stack of FOR and GOSUB is emptied
RT_STATIC void rt_load(void)
{
    rt.count = 0;
}


// RESTORE: READ starts again at the first item
RT_STATIC void rt_restore(void)
{
    rt.data_next = 0;
}


// The next item for READ in 'line'
static const rt_data_item* rt_read(line_number line)
{
    if (rt.data_next == rt.data_count) {
        rt_fail(line, "Out of data: READ finds no more items of DATA (the program has $N)",
                rt.data_count);
    }
    return &rt.data[rt.data_next++];
}


// READ of a number in 'line'. As on the C64, an item that is not a number is
// a syntax error in the line of its DATA
RT_STATIC floating rt_read_number(line_number line)
{
    const rt_data_item* item = rt_read(line);
    if (!item->is_number) {
        rt_fail(item->line, "Syntax error: \"$R\" in DATA is not a number, as READ in line "
                "$L needs", range_n(item->text, item->len), line);
    }
    return item->number;
}


// READ of a string in 'line'
RT_STATIC bstring rt_read_string(line_number line)
{
    const rt_data_item* item = rt_read(line);
    return bstr_from_utf8_lenient(range_n(item->text, item->len));
}


// Standard input has ended, which the keyboard of the C64 never does. As for
// the end of a file, ST gets 64, so a program can tell; the C64 sets it so
// for INPUT# and GET#, not for INPUT and GET
static void rt_input_ended(void)
{
    runtime.memory.ram[MEMORY_ST] |= 64;
}


// Write 'prompt' and read a line from the keyboard for INPUT. When standard
// input is not a terminal, which shows the line, it is written, so the
// output looks as on the screen. At the end of the input the line is empty.
// Returns false if the line is empty
static bool rt_input_line(const char* prompt)
{
    oputz(&std_output, prompt);
    fflush(stdout);
    if (!input_read(&std_input)) {
        rt_input_ended();
        oputc(&std_output, '\n');
    } else if (!keyboard_is_terminal()) {
        oputr(&std_output, range_n(runtime.input.text, runtime.input.len));
        oputc(&std_output, '\n');
    } else {
        std_output.column = 0;
    }
    return runtime.input.len > 0;
}


// INPUT in 'line' is a loop with this as its condition. The first time, it
// writes the prompt, which may be NULL, and "? ", and reads a line; so it
// does after a field that cannot be read. After the last field, or an empty
// first line, it is false. As on the C64, an empty first line ends INPUT at
// once, and the variables keep their values
RT_STATIC bool rt_input(const char* prompt)
{
    if (rt.input_over) {
        rt.input_over = false;
        return false;
    }
    if (prompt) {
        oputz(&std_output, prompt);
    }
    return rt_input_line("? ");
}


// After a field that cannot be read, INPUT starts again with its prompt.
// The C64 says "?REDO FROM START"; here it is in lower case, as the C64
// has no lower case when it starts, and says why
static bool rt_redo(void)
{
    const input_state* in = &runtime.input;
    switch (in->problem) {
        case input_not_number:
            oprint(&std_output, "?Redo from start: \"$R\" is not a number\n", in->bad);
            break;
        case input_quoted_number:
            oputz(&std_output, "?Redo from start: a number cannot be in quotes\n");
            break;
        case input_after_quote:
            oprint(&std_output, "?Redo from start: \"$R\" comes after the closing quote\n",
                   in->bad);
            break;
    }
    return false;
}


// The next number of INPUT in 'line', from a new line after "?? " if the
// line has no more; an empty one there is an empty field, so 0 or "", as on
// the C64. Returns false if INPUT must start again
RT_STATIC bool rt_input_number(floating* value, line_number line)
{
    for (;;) {
        input_result result = input_number(value);
        if (result == input_ok) {
            if (isinf(*value)) {
                rt_fail(line, "Overflow: the number typed for INPUT is too large");
            }
            return true;
        }
        if (result == input_redo) {
            return rt_redo();
        }
        rt_input_line("?? ");
    }
}


// The next string of INPUT, as rt_input_number()
RT_STATIC bool rt_input_string(bstring* value)
{
    for (;;) {
        input_result result = input_string(value);
        if (result == input_ok) {
            return true;
        }
        if (result == input_redo) {
            return rt_redo();
        }
        rt_input_line("?? ");
    }
}


// After the last field of INPUT: what is left of the line is ignored, as it
// says, with what it is, in lower case as for rt_redo(), and the loop ends
RT_STATIC void rt_input_end(void)
{
    char_range rest;
    if (input_extra(&rest)) {
        oprint(&std_output, "?Extra ignored: \"$R\"\n", rest);
    }
    rt.input_over = true;
}


// 'key', taken by GET or GET#, as BASIC gives it: CHR$(0) is "", as on the
// C64, where 0 means that there is no key, so a byte 0 read from a file is
// "" too. ASC(A$+CHR$(0)) is 0 for it, as programs on the C64 read bytes
static bstring rt_got(bstring key)
{
    if (bstr_len(key) == 1 && bstr_at(key, 0) == 0) {
        bstr_release(key);
        return NULL;
    }
    return key;
}


// GET: the key waiting, or "" if there is none. What the program
// has written is shown first, as it may wait for a key. At the end of the
// input there is no key, and ST is 64
RT_STATIC bstring rt_get_string(void)
{
    fflush(stdout);
    bstring key = NULL;
    if (!input_key(&std_input, &key)) {
        rt_input_ended();
    }
    return rt_got(key);
}


// GET of a number in 'line'. As on the C64, a digit is its value, and no key
// is 0, as are the keys that begin a number or end a field ("+", ",", "."
// and so on); any other key is an error
static floating rt_key_number(bstring key, line_number line);
RT_STATIC bstring rt_get_file_string(void);


RT_STATIC floating rt_get_number(line_number line)
{
    return rt_key_number(rt_get_string(), line);
}


// GET# of a number in 'line', as rt_get_number(), from rt_in
RT_STATIC floating rt_get_file_number(line_number line)
{
    return rt_key_number(rt_get_file_string(), line);
}


// 'key', which is released, as a number for GET in 'line'
static floating rt_key_number(bstring key, line_number line)
{
    char_range text = bstr_getr(key);
    floating value = 0;
    if (!(text.len == 1 && (text.str[0] == ',' || text.str[0] == ':')) && !text_val(text, &value)) {
        unsigned char first = (unsigned char)text.str[0];
        if (first < 0x20u || first == 0x7Fu) {
            rt_fail(line, "Syntax error: GET reads the key CHR$$($N), which is not a number",
                    (size_t)first);
        }
        rt_fail(line, "Syntax error: GET reads the key \"$R\", which is not a number", text);
    }
    bstr_release(key);
    return value;
}


//-----------------------------------------------------------------------------
//  Logical files: OPEN, CLOSE, CMD, PRINT#, INPUT# and GET#
//-----------------------------------------------------------------------------

// 'num' as a byte for 'what' in 'line': file numbers, devices and secondary
// addresses are bytes on the C64 too, so a number outside 0-255 is an error
static int rt_byte(floating num, line_number line, const char* what)
{
    integer whole = rt_whole(num, line, what);
    if (whole < 0 || whole > 255) {
        rt_fail(line, "Illegal quantity: $F is not 0 to 255, as $Z must be", num, what);
    }
    return (int)whole;
}


// The open file 'num', which 'what' uses in 'line'
static rt_file* rt_file_of(floating num, const char* what, line_number line)
{
    int number = rt_byte(num, line, "a file number");
    if (!rt.files[number].open) {
        rt_fail(line, "File not open: $Z uses file $N, which is not open", what, (size_t)number);
    }
    return &rt.files[number];
}


// The name of the device of 'file', for messages
static const char* rt_device_name(const rt_file* file)
{
    switch (file->device) {
        case RT_KEYBOARD:   return "the keyboard";
        case RT_SCREEN:     return "the screen";
        default:            return "the printer";
    }
}


// Whether 'file' is on a disk drive
static bool rt_on_disk(const rt_file* file)
{
    return file->device >= DISK_FIRST && file->device < DISK_FIRST + DISK_DEVICES;
}


// A disk, the native directory 'path', as device 'device', as --disk says;
// read-only with ",ro"
RT_STATIC void rt_disk(int device, const char* path, bool read_only)
{
    disk_attach(device, dir_drive_new(path, read_only));
}


// An embedded disk, a directory named 'name' with the 'count' files of
// 'files', as device 'device', as --disk with ",embed" says; read-write with
// ",rw", so what is written is in the memory until the program ends
RT_STATIC void rt_disk_embedded(int device, const char* name, const drive_static_file* files,
                                size_t count, bool read_only)
{
    disk_attach(device, mem_drive_new(name, files, count, read_only));
}


// An embedded disk image as device 'device', as --disk with a .d64 image and
// ",embed" says; read-write with ",rw", so what is written is in the memory
// until the program ends
RT_STATIC void rt_disk_image(int device, const drive_image* image, bool read_only)
{
    disk_attach(device, image_drive_new(image, read_only));
}


// A .d64 image 'path' as device 'device', read when the program starts and
// written whenever it is changed, as --disk with a .d64 image says;
// read-only with ",ro"
RT_STATIC void rt_disk_d64(int device, const char* path, bool read_only)
{
    disk_attach(device, d64_drive_new(path, read_only));
}


// OPEN in 'line'. The keyboard (0), the screen (3), the printer (4) and the
// disk drives that --disk gives (8 to 15) can be opened; the printer writes
// to standard output, as the screen does. The name is borrowed; only a disk
// uses it, and the secondary address. Errors on a disk are silent, as on the
// C64: they are in its error channel
RT_STATIC void rt_open(floating num, floating device, floating secondary, bstring name,
                       line_number line)
{
    int number = rt_byte(num, line, "a file number");
    int dev = rt_byte(device, line, "a device");
    int sa = rt_byte(secondary, line, "a secondary address");
    if (rt.files[number].open) {
        rt_fail(line, "File open: file $N is already open", (size_t)number);
    }
    if (dev == 1) {
        rt_fail(line, "Device not present: device 1, the tape, is not supported");
    } else if (dev == 2) {
        rt_fail(line, "Device not present: device 2, RS-232, is not supported");
    } else if (dev >= DISK_FIRST && dev < DISK_FIRST + DISK_DEVICES) {
        if (!disk_present(dev)) {
            rt_fail(line, "Device not present: device $N has no disk (see --disk)", (size_t)dev);
        }
        if (sa > 15) {
            rt_fail(line, "Illegal quantity: $N is not 0 to 15, as a secondary address of a disk "
                    "must be", (size_t)sa);
        }
    } else if (dev >= 16 && dev <= 30) {
        rt_fail(line, "Device not present: device $N, a disk drive, is not supported",
                (size_t)dev);
    } else if (dev != RT_KEYBOARD && dev != RT_SCREEN && dev != RT_PRINTER) {
        rt_fail(line, "Device not present: there is no device $N", (size_t)dev);
    }
    rt.files[number].open = true;
    rt.files[number].device = dev;
    rt.files[number].secondary = sa;
    if (rt_on_disk(&rt.files[number])) {
        disk_open(dev, sa, bstr_getr(name));
    }
}


// The device of SAVE or VERIFY, 'what', in 'line': a disk, 8 to 15, where
// device 1, the tape, and no device are device 8, as for LOAD
static int rt_program_device(floating device, const char* what, line_number line)
{
    int dev = rt_byte(device, line, "a device");
    if (dev == 1) {
        dev = DISK_FIRST;
    }
    if (dev < DISK_FIRST || dev >= DISK_FIRST + DISK_DEVICES) {
        rt_fail(line, "Device not present: $Z needs a disk, device 8 to 15, not device $N", what,
                (size_t)dev);
    }
    if (!disk_present(dev)) {
        rt_fail(line, "Device not present: device $N has no disk (see --disk)", (size_t)dev);
    }
    return dev;
}


// The checks of SAVE and VERIFY, 'what', of 'prog' as 'name' in 'line'.
// Returns whether it is of the program as the C64 saves it, or as text
static bool rt_program_checks(const rt_program* prog, bstring name, floating secondary,
                              const char* what, line_number line)
{
    rt_byte(secondary, line, "a secondary address");
    if (bstr_len(name) == 0) {
        rt_fail(line, "Missing file name: $Z on a disk needs the name of a file", what);
    }
    bool prg = disk_is_prg(bstr_getr(name));
    if (prg && !prog->prg) {
        rt_fail(line, "Illegal quantity: line $L of the program has a character that is not in "
                "PETSCII, so $Z can only use a native path, as text", prog->bad_line, what);
    }
    return prg;
}


// The UTF-8 of the code point 'code', 0 to 255, into 'bytes'; its length
static size_t rt_byte_utf8(char* bytes, unsigned char code)
{
    return utf8_encode(bytes, (codepoint)code);
}


// SAVE 'name', 'device', 'secondary' in 'line': write 'prog', as the C64
// saves it for a CBM name, or as LIST shows it for a native path, see
// disk_is_prg(). As on the C64, errors of the disk are silent, in the error
// channel. The secondary address is ignored
RT_STATIC void rt_save(const rt_program* prog, bstring name, floating device,
                       floating secondary, line_number line)
{
    int dev = rt_program_device(device, "SAVE", line);
    bool prg = rt_program_checks(prog, name, secondary, "SAVE", line);
    if (!disk_open_program(dev, true, bstr_getr(name))) {
        return;
    }
    ostream* out = disk_output(dev, 1);
    if (prg) {
        for (size_t i = 0; i < prog->prg_len; ++i) {
            char bytes[UTF8_MAX_UNITS];
            oputr(out, range_n(bytes, rt_byte_utf8(bytes, (unsigned char)prog->prg[i])));
        }
    } else {
        for (size_t i = 0; i < prog->count; ++i) {
            oprint(out, "$L $Z", prog->lines[i].line, prog->lines[i].text);
            print_newline(out);
        }
    }
    disk_close(dev, 1);
}


// Whether the next bytes of 'in' are 'expect'
static bool rt_reads(istream* in, char_range expect)
{
    for (size_t i = 0; i < expect.len; ++i) {
        if (istream_get(in, istream_wait) != (unsigned char)expect.str[i]) {
            return false;
        }
    }
    return true;
}


// Whether 'in' holds 'prog' as rt_save() writes it, and nothing more
static bool rt_reads_program(istream* in, const rt_program* prog, bool prg)
{
    if (prg) {
        for (size_t i = 0; i < prog->prg_len; ++i) {
            char bytes[UTF8_MAX_UNITS];
            if (!rt_reads(in, range_n(bytes, rt_byte_utf8(bytes, (unsigned char)prog->prg[i])))) {
                return false;
            }
        }
    } else {
        for (size_t i = 0; i < prog->count; ++i) {
            char number[16];
            snprintf(number, sizeof(number), "%lu ", (unsigned long)prog->lines[i].line);
            if (!rt_reads(in, range_z(number)) || !rt_reads(in, range_z(prog->lines[i].text))
                    || istream_get(in, istream_wait) != '\r') {
                return false;
            }
        }
    }
    // Only as for a line does a disk tell its end, not with CHR$(199)
    return istream_get(in, istream_line) == ISTREAM_END;
}


// VERIFY 'name', 'device', 'secondary' in 'line': whether the file holds
// 'prog' as SAVE writes it. If not, the program stops, as on the C64, with
// "Verify error", or "File not found" if the file cannot be read
RT_STATIC void rt_verify(const rt_program* prog, bstring name, floating device,
                         floating secondary, line_number line)
{
    int dev = rt_program_device(device, "VERIFY", line);
    bool prg = rt_program_checks(prog, name, secondary, "VERIFY", line);
    if (!disk_open_program(dev, false, bstr_getr(name))) {
        disk_close(dev, 0);
        rt_fail(line, "File not found: \"$R\" could not be read on device $N",
                bstr_getr(name), (size_t)dev);
    }
    bool same = rt_reads_program(disk_input(dev, 0), prog, prg);
    disk_close(dev, 0);
    if (!same) {
        rt_fail(line, "Verify error: \"$R\" on device $N is not the program", bstr_getr(name),
                (size_t)dev);
    }
}


// An error if a character above 255 was written to 'file', a file of bytes
// on a disk, in 'line'
static void rt_check_bytes(const rt_file* file, line_number line)
{
    uint32_t code = disk_not_byte(file->device, file->secondary);
    if (code) {
        rt_fail(line, "Illegal quantity: CHR$$($N) cannot be written to a file of bytes, "
                "which only holds CHR$$(0) to CHR$$(255)", (size_t)code);
    }
}


// CLOSE in 'line'. As on the C64, a file that is not open is no error. If
// CMD writes to the file, PRINT writes to the screen again
RT_STATIC void rt_close(floating num, line_number line)
{
    int number = rt_byte(num, line, "a file number");
    rt_file* file = &rt.files[number];
    if (file->open && rt_on_disk(file)) {
        rt_check_bytes(file, line);
        disk_close(file->device, file->secondary);
    }
    file->open = false;
    if (rt.cmd == number) {
        rt.cmd = -1;
        rt_out = &std_output;
    }
}


// The output of 'file' for 'what' in 'line', which must be able to write
static ostream* rt_output_of(const rt_file* file, const char* what, line_number line)
{
    if (file->device == RT_KEYBOARD) {
        rt_fail(line, "Not output file: $Z writes to a file of the keyboard", what);
    }
    if (rt_on_disk(file)) {
        return disk_output(file->device, file->secondary);
    }
    return &std_output;
}


// PRINT# in 'line' writes to file 'num' until rt_print_done()
RT_STATIC void rt_print_to(floating num, line_number line)
{
    rt_file* file = rt_file_of(num, "PRINT#", line);
    rt_out = rt_output_of(file, "PRINT#", line);
    rt.printing = file;
}


// After PRINT# in 'line', PRINT writes to the screen again, also after CMD,
// as on the C64
RT_STATIC void rt_print_done(line_number line)
{
    if (rt.printing && rt_on_disk(rt.printing)) {
        rt_check_bytes(rt.printing, line);
    }
    rt.printing = NULL;
    rt.cmd = -1;
    rt_out = &std_output;
}


// CMD in 'line': PRINT writes to file 'num' from now on, until PRINT# or
// CLOSE of the file
RT_STATIC void rt_cmd(floating num, line_number line)
{
    int number = rt_byte(num, line, "a file number");
    rt_out = rt_output_of(rt_file_of(num, "CMD", line), "CMD", line);
    rt.cmd = number;
}


// The input of file 'num' for 'what' in 'line', which must be able to read:
// the keyboard or a disk. INPUT# and GET# read from it, rt_in
static void rt_input_of(floating num, const char* what, line_number line)
{
    const rt_file* file = rt_file_of(num, what, line);
    if (file->device == RT_SCREEN) {
        rt_fail(line, "Not supported: $Z from the screen is not supported yet", what);
    }
    if (rt_on_disk(file)) {
        rt_in = disk_input(file->device, file->secondary);
        return;
    }
    if (file->device != RT_KEYBOARD) {
        rt_fail(line, "Not input file: $Z reads from a file of $Z", what, rt_device_name(file));
    }
    rt_in = &std_input;
}


// Read a line for INPUT#, without a prompt, which the terminal shows, if it
// is one; at the end of the input it is empty, and ST is 64
static void rt_input_file_line(void)
{
    if (!input_read(rt_in) && rt_in == &std_input) {
        rt_input_ended();
    }
    if (rt_in == &std_input && keyboard_is_terminal()) {
        std_output.column = 0;      // The terminal has shown the line and its end
    }
}


// INPUT# in 'line' begins: file 'num' must be an input file, and a line is
// read from it. As on the C64, INPUT# writes no prompt, asks for the rest of
// its values without "??", and ignores more without a word
RT_STATIC void rt_input_file(floating num, line_number line)
{
    rt_input_of(num, "INPUT#", line);
    rt_input_file_line();
}


// The next number of INPUT# in 'line'. As on the C64, a value that is not a
// number is an error (FILE DATA), not a "?REDO FROM START"
RT_STATIC floating rt_input_file_number(line_number line)
{
    for (;;) {
        floating value = 0;
        input_result result = input_number(&value);
        if (result == input_ok) {
            if (isinf(value)) {
                rt_fail(line, "Overflow: the number INPUT# reads is too large");
            }
            return value;
        }
        if (result == input_redo) {
            const input_state* in = &runtime.input;
            if (in->problem == input_quoted_number) {
                rt_fail(line, "File data: INPUT# reads a number in quotes");
            } else if (in->problem == input_after_quote) {
                rt_fail(line, "File data: INPUT# reads \"$R\" after a closing quote", in->bad);
            }
            rt_fail(line, "File data: INPUT# reads \"$R\", which is not a number", in->bad);
        }
        rt_input_file_line();
    }
}


// The next string of INPUT# in 'line'
RT_STATIC bstring rt_input_file_string(line_number line)
{
    for (;;) {
        bstring value = NULL;
        input_result result = input_string(&value);
        if (result == input_ok) {
            return value;
        }
        if (result == input_redo) {
            rt_fail(line, "File data: INPUT# reads \"$R\" after a closing quote",
                    runtime.input.bad);
        }
        rt_input_file_line();
    }
}


// GET# in 'line': file 'num' must be an input file; then each key, or
// character of a file, is taken by rt_get_file_string()
RT_STATIC void rt_get_file(floating num, line_number line)
{
    rt_input_of(num, "GET#", line);
}


// The next key or character of GET#, as GET takes a key, from rt_in
RT_STATIC bstring rt_get_file_string(void)
{
    bstring key = NULL;
    if (!input_key(rt_in, &key) && rt_in == &std_input) {
        rt_input_ended();
    }
    return rt_got(key);
}


// ST: the status of I/O, which is 0 until there is I/O, and 64 once standard
// input has ended. As on the C64, it is the byte at address 144, so POKE 144
// changes it and PEEK(144) reads it (runtime/memory.h)
RT_STATIC floating rt_st(void)
{
    return (floating)runtime.memory.ram[MEMORY_ST];
}


// SYSTEM 'command': run it in the shell of the system, with the terminal as
// it was found, and set ST to its exit status (etc/system.txt)
RT_STATIC void rt_system(bstring command, line_number line)
{
    (void)line;
    screen_suspend(&std_output);
    keyboard_restore();
    fflush(stderr);
    int status = system_run(bstr_getz(command));
    screen_resume(&std_output);
    runtime.memory.ram[MEMORY_ST] = (unsigned char)status;
}


// ENV$('name'): the variable of the environment, "" if it has none. What is
// not UTF-8 is read as U+FFFD, as the arguments are
RT_STATIC bstring rt_env(bstring name)
{
    const char* value = system_env(bstr_getz(name));
    return value ? bstr_from_utf8_lenient(range_z(value)) : NULL;
}


// 'num' as an address of the memory for 'what' in 'line': 0 to 65535
static unsigned rt_address(floating num, line_number line, const char* what)
{
    integer whole = rt_whole(num, line, what);
    if (whole < 0 || whole > 65535) {
        rt_fail(line, "Illegal quantity: $F is not 0 to 65535, as $Z must be", num, what);
    }
    return (unsigned)whole;
}


// POKE 'address', 'value' in 'line'
RT_STATIC void rt_poke(floating address, floating value, line_number line)
{
    unsigned at = rt_address(address, line, "the address of POKE");
    memory_poke(at, (unsigned)rt_byte(value, line, "the value of POKE"));
}


// PEEK('address') in 'line'
RT_STATIC floating rt_peek(floating address, line_number line)
{
    return (floating)memory_peek(rt_address(address, line, "the address of PEEK"));
}


// WAIT 'address', 'mask', 'flip' in 'line': wait until the byte at 'address',
// XOR 'flip', has a bit of 'mask' set, as on the C64. Between its looks at
// the memory it waits a jiffy, and keys typed go into the keyboard buffer,
// as the C64 puts them there 60 times a second, so WAIT 198,255 waits for a
// key. What the program has written is shown first. When the input has
// ended, no key can come, so a WAIT for the keyboard buffer ends, and ST is
// 64, as for GET. Anything else can wait for ever, as on the C64, until the
// program is stopped
RT_STATIC void rt_wait(floating address, floating mask, floating flip, line_number line)
{
    unsigned at = rt_address(address, line, "the address of WAIT");
    unsigned bits = (unsigned)rt_byte(mask, line, "the mask of WAIT");
    unsigned invert = (unsigned)rt_byte(flip, line, "the XOR value of WAIT");
    fflush(stdout);
    screen_show(&std_output, false);
    while (((memory_peek(at) ^ invert) & bits) == 0) {
        if (!keyboard_tick() && at == MEMORY_KEYS) {
            rt_input_ended();
            break;
        }
        if (((memory_peek(at) ^ invert) & bits) != 0) {
            break;
        }
        clock_wait_jiffy();
    }
}


// TI$ = 'str' in 'line': six digits, HHMMSS, which set the clock. Anything
// else is an error, as on the C64
RT_STATIC void rt_set_clock(bstring str, line_number line)
{
    uint64_t jiffies;
    if (!clock_parse_hms(str, &jiffies)) {
        rt_fail(line, "Illegal quantity: TI$$ is set to \"$B\", but must be six digits, "
                "HHMMSS, of a time of day", str);
    }
    clock_set(jiffies);
}


// CONT in a running program, which goes on with CONT itself, so the
// program never ends. What it has written is shown first, as it would
// otherwise stay in the buffer for ever
RT_STATIC void rt_cont(void)
{
    fflush(stdout);
}


// An array of floating point numbers, integers or strings. Its number of
// dimensions is fixed by the program, the size of each only when it is
// dimensioned, by DIM or by its first use; until then 'data' is NULL
typedef enum {
    rt_floats,
    rt_integers,
    rt_strings,
} rt_array_kind;


typedef struct {
    const char*     name;   // As the program wrote it, for messages
    size_t          rank;   // Number of dimensions
    rt_array_kind   kind;   // What the elements are
    size_t*         sizes;  // Number of elements in each: the bound + 1
    size_t          count;  // Number of elements in all
    void*           data;   // Row by row, the last index varying fastest
} rt_array;


// Dimension 'array' with the bounds in 'bounds', one for each dimension, in
// 'line'. The C64 limits the bounds to 32767, a detail no program that works
// on it depends on, so only a negative bound and an array too large for the
// memory are errors
static void rt_dimension(rt_array* array, const floating* bounds, line_number line)
{
    size_t* sizes = xmalloc_array(size_t, array->rank);
    size_t element = array->kind == rt_strings  ? sizeof(bstring)
                   : array->kind == rt_integers ? sizeof(integer)
                   : sizeof(floating);
    size_t count = 1;
    for (size_t k = 0; k < array->rank; ++k) {
        if (bounds[k] < 0) {
            xfree(sizes);
            rt_fail(line, "Illegal quantity: the bound of $Z() is $F, but must not be negative",
                    array->name, bounds[k]);
        }
        if (!(bounds[k] < (floating)(SIZE_MAX / element))
            || (sizes[k] = (size_t)bounds[k] + 1) > SIZE_MAX / element / count) {
            xfree(sizes);
            rt_fail(line, "Out of memory: $Z() is too large", array->name);
        }
        count *= sizes[k];
    }
    array->sizes = sizes;
    array->count = count;
    // Zeroed: 0 for numbers, and NULL, the empty string, for strings
    array->data = xcalloc(count, element);
}


// DIM of 'array' in 'line', with a bound for each dimension. As on the C64,
// an array can only be dimensioned once, until CLR
RT_STATIC void rt_dim(rt_array* array, const floating* bounds, line_number line)
{
    if (array->data) {
        rt_fail(line, "Redim'd array: $Z() is dimensioned already, by DIM or by its use",
                array->name);
    }
    rt_dimension(array, bounds, line);
}


// The place of the element of 'array' with an index for each dimension in
// 'index', in 'line'. As on the C64, an array not dimensioned yet gets the
// bound 10 in every dimension, and an index is truncated and must be within
// its bound
// PERF: a loop over the dimensions and an array of indices for each use;
//       specialized code for one and two dimensions, and checks the
//       analysis can show are not needed, could be left out
RT_NOINLINE static size_t rt_offset(rt_array* array, const floating* index, line_number line)
{
    if (!array->data) {
        floating* bounds = xmalloc_array(floating, array->rank);
        for (size_t k = 0; k < array->rank; ++k) {
            bounds[k] = 10;
        }
        rt_dimension(array, bounds, line);
        xfree(bounds);
    }
    size_t offset = 0;
    for (size_t k = 0; k < array->rank; ++k) {
        floating i = index[k];
        if (i < 0) {
            rt_fail(line, "Illegal quantity: an index of $Z() is $F, but must not be negative",
                    array->name, i);
        }
        if (!(i < (floating)array->sizes[k])) {
            rt_fail(line, "Bad subscript: index $N of $Z() is $F, but its bound is $N", k + 1,
                    array->name, i, array->sizes[k] - 1);
        }
        offset = offset * array->sizes[k] + (size_t)i;
    }
    return offset;
}


// rt_offset() of a one-dimensional 'array' and the index 'i': at once where
// the array is dimensioned and 'i' within its bound, as it almost always is
RT_STATIC size_t rt_offset1(rt_array* array, floating i, line_number line)
{
    // The sizes are far below 2^63, and a signed conversion is quicker
    if (array->data && i >= 0 && i < (floating)(integer)array->sizes[0]) {
        return (size_t)i;
    }
    return rt_offset(array, &i, line);
}


// rt_offset1() of an index that the generated code has as an integer
RT_STATIC size_t rt_ioffset1(rt_array* array, integer i, line_number line)
{
    if (array->data && i >= 0 && (size_t)i < array->sizes[0]) {
        return (size_t)i;
    }
    floating index = (floating)i;
    return rt_offset(array, &index, line);
}


// rt_offset2() of indices that the generated code has as integers
RT_STATIC size_t rt_ioffset2(rt_array* array, integer i, integer j, line_number line)
{
    if (array->data && i >= 0 && j >= 0 && (size_t)i < array->sizes[0]
            && (size_t)j < array->sizes[1]) {
        return (size_t)i * array->sizes[1] + (size_t)j;
    }
    floating index[2] = { (floating)i, (floating)j };
    return rt_offset(array, index, line);
}


// rt_offset() of a two-dimensional 'array' and the indices 'i' and 'j', as
// rt_offset1()
RT_STATIC size_t rt_offset2(rt_array* array, floating i, floating j, line_number line)
{
    if (array->data && i >= 0 && j >= 0 && i < (floating)(integer)array->sizes[0]
            && j < (floating)(integer)array->sizes[1]) {
        return (size_t)i * array->sizes[1] + (size_t)j;
    }
    floating index[2] = { i, j };
    return rt_offset(array, index, line);
}


// The elements of arrays with one and two dimensions, as rt_elem(),
// rt_ielem() and rt_selem(), with the indices as arguments
RT_STATIC floating* rt_elem1(rt_array* array, floating i, line_number line)
{
    size_t offset = rt_offset1(array, i, line);
    return (floating*)array->data + offset;
}


RT_STATIC floating* rt_elem2(rt_array* array, floating i, floating j, line_number line)
{
    size_t offset = rt_offset2(array, i, j, line);
    return (floating*)array->data + offset;
}


RT_STATIC integer* rt_ielem1(rt_array* array, floating i, line_number line)
{
    size_t offset = rt_offset1(array, i, line);
    return (integer*)array->data + offset;
}


RT_STATIC integer* rt_ielem2(rt_array* array, floating i, floating j, line_number line)
{
    size_t offset = rt_offset2(array, i, j, line);
    return (integer*)array->data + offset;
}


RT_STATIC bstring* rt_selem1(rt_array* array, floating i, line_number line)
{
    size_t offset = rt_offset1(array, i, line);
    return (bstring*)array->data + offset;
}


RT_STATIC bstring* rt_selem2(rt_array* array, floating i, floating j, line_number line)
{
    size_t offset = rt_offset2(array, i, j, line);
    return (bstring*)array->data + offset;
}


// The same, with indices that the generated code has as integers
RT_STATIC floating* rt_elemi1(rt_array* array, integer i, line_number line)
{
    size_t offset = rt_ioffset1(array, i, line);
    return (floating*)array->data + offset;
}


RT_STATIC floating* rt_elemi2(rt_array* array, integer i, integer j, line_number line)
{
    size_t offset = rt_ioffset2(array, i, j, line);
    return (floating*)array->data + offset;
}


RT_STATIC integer* rt_ielemi1(rt_array* array, integer i, line_number line)
{
    size_t offset = rt_ioffset1(array, i, line);
    return (integer*)array->data + offset;
}


RT_STATIC integer* rt_ielemi2(rt_array* array, integer i, integer j, line_number line)
{
    size_t offset = rt_ioffset2(array, i, j, line);
    return (integer*)array->data + offset;
}


RT_STATIC bstring* rt_selemi1(rt_array* array, integer i, line_number line)
{
    size_t offset = rt_ioffset1(array, i, line);
    return (bstring*)array->data + offset;
}


RT_STATIC bstring* rt_selemi2(rt_array* array, integer i, integer j, line_number line)
{
    size_t offset = rt_ioffset2(array, i, j, line);
    return (bstring*)array->data + offset;
}


// The element of an array of numbers, see rt_offset(). The offset is found
// first, as it may dimension the array and so set 'data'
RT_STATIC floating* rt_elem(rt_array* array, const floating* index, line_number line)
{
    size_t offset = rt_offset(array, index, line);
    return (floating*)array->data + offset;
}


// The element of an array of integers, see rt_elem()
RT_STATIC integer* rt_ielem(rt_array* array, const floating* index, line_number line)
{
    size_t offset = rt_offset(array, index, line);
    return (integer*)array->data + offset;
}


// The element of an array of strings, see rt_elem()
RT_STATIC bstring* rt_selem(rt_array* array, const floating* index, line_number line)
{
    size_t offset = rt_offset(array, index, line);
    return (bstring*)array->data + offset;
}


// --args: the number of arguments for the program, for NAME%
RT_STATIC integer rt_arg_count(void)
{
    return (integer)rt.argc;
}


// --args: the arguments for the program into 'array', NAME$(), dimensioned
// to hold them from 1 on, with the name of the program at 0. They are read
// as UTF-8, with U+FFFD for what is not valid UTF-8 or Unicode
RT_STATIC void rt_args(rt_array* array)
{
    floating bound = (floating)rt.argc;
    rt_dimension(array, &bound, NO_LINE_NUMBER);
    bstring* strings = (bstring*)array->data;
    strings[0] = bstr_from_utf8_lenient(cmdline_ego());
    for (int i = 0; i < rt.argc; ++i) {
        strings[i + 1] = bstr_from_utf8_lenient(range_z(rt.argv[i]));
    }
}


// CLR: the array is gone, and is dimensioned again by DIM or its next use
RT_STATIC void rt_clr_array(rt_array* array)
{
    if (array->kind == rt_strings && array->data) {
        for (size_t i = 0; i < array->count; ++i) {
            bstr_release(((bstring*)array->data)[i]);
        }
    }
    xfree(array->data);
    xfree(array->sizes);
    array->data = NULL;
    array->sizes = NULL;
    array->count = 0;
}


// A count of 'what' in 'line', as for ON and TAB, truncated. The C64 wants
// it from 0 to 255, as it reads it into a byte, but that is a detail of the
// C64 that no program that works on it depends on, so only a negative
// number, which has no meaning, and one too large for 64 bits are errors
static uint64_t rt_count(floating num, line_number line, const char* what)
{
    if (num < 0) {
        rt_fail(line, "Illegal quantity: the number of $Z is $F, but must not be negative",
                what, num);
    }
    if (!(num < 18446744073709551616.0)) {
        rt_fail(line, "Illegal quantity: the number of $Z is $F, which is too large", what,
                num);
    }
    return (uint64_t)num;
}


// The number of ON in 'line': which of its line numbers to go to, counted
// from 1, truncated; 0 and a number past the last line number go on after
// ON. As on the C64, it must be from 0 to 255 (also not -0.5)
RT_STATIC int rt_on(floating num, line_number line)
{
    if (!(num >= 0 && num < 256)) {
        rt_fail(line, "Illegal quantity: the number of ON is $F, but must be from 0 to 255",
                num);
    }
    return (int)num;
}


// A count for a size_t; one too large could never be done anyway
static size_t rt_size(uint64_t count)
{
    return count <= SIZE_MAX ? (size_t)count : SIZE_MAX;
}


// TAB( and SPC( of PRINT in 'line'
RT_STATIC void rt_tab(floating num, line_number line)
{
    print_tab(rt_out, rt_size(rt_count(num, line, "TAB")));
}


RT_STATIC void rt_spc(floating num, line_number line)
{
    print_spc(rt_out, rt_size(rt_count(num, line, "SPC")));
}


// FRE: the free memory, which a modern system cannot tell, so a fixed
// amount, 2^29: large, but far from any limit when added to, and with no
// more than 9 digits, so PRINT writes it in full. The argument, of any type
// on the C64, is not used
RT_STATIC floating rt_fre(floating ignored)
{
    unused(ignored);
    return 536870912.0;
}


// POS: the column of the output, which is not limited to 80, as the logical
// lines of the C64 screen are. The argument is not used
RT_STATIC floating rt_pos(floating ignored)
{
    unused(ignored);
    return (floating)std_output.column;
}


// STOP in 'line'. The program ends after it, as after END, but first says
// where, as the C64 does with "BREAK IN"
RT_STATIC void rt_stop(line_number line)
{
    print_finish(&std_output);
    oprint(&std_output, "Break in line $L\n", line);
}


// 'num' as an integer for AND, OR and NOT in 'line'. As on the C64 it is
// rounded down, as by INT, but the integer has 64 bits, not 16, so only a
// number outside of that is an error
static int64_t rt_logical_int(floating num, line_number line)
{
    return rt_whole(num, line, "AND, OR and NOT");
}


// AND of two numbers in 'line', bit by bit
RT_STATIC floating rt_and(floating left, floating right, line_number line)
{
    return (floating)(rt_logical_int(left, line) & rt_logical_int(right, line));
}


// OR of two numbers in 'line', bit by bit
RT_STATIC floating rt_or(floating left, floating right, line_number line)
{
    return (floating)(rt_logical_int(left, line) | rt_logical_int(right, line));
}


// NOT of a number in 'line', bit by bit
RT_STATIC floating rt_not(floating num, line_number line)
{
    return (floating)~rt_logical_int(num, line);
}


// The arithmetic operators in 'line'. As the program never gets infinity or
// NaN, a result that is infinite is an overflow, as on the C64, though the
// limit is much higher. Division by 0 is an error, also of 0
RT_STATIC floating rt_add(floating left, floating right, line_number line)
{
    floating result = left + right;
    if (isinf(result)) {
        rt_fail(line, "Overflow: $F + $F is too large", left, right);
    }
    return result;
}


RT_STATIC floating rt_sub(floating left, floating right, line_number line)
{
    floating result = left - right;
    if (isinf(result)) {
        rt_fail(line, "Overflow: $F - $F is too large", left, right);
    }
    return result;
}


RT_STATIC floating rt_mul(floating left, floating right, line_number line)
{
    floating result = left * right;
    if (isinf(result)) {
        rt_fail(line, "Overflow: $F * $F is too large", left, right);
    }
    return result;
}


RT_STATIC floating rt_div(floating left, floating right, line_number line)
{
    if (right == 0) {
        rt_fail(line, "Division by zero: $F / 0", left);
    }
    floating result = left / right;
    if (isinf(result)) {
        rt_fail(line, "Overflow: $F / $F is too large", left, right);
    }
    return result;
}


// SQR in 'line'. As on the C64, the number must not be negative
RT_STATIC floating rt_sqr(floating num, line_number line)
{
    if (num < 0) {
        rt_fail(line, "Illegal quantity: SQR of $F, but the number must not be negative", num);
    }
    return sqrt(num);
}


// LOG in 'line'. As on the C64, the number must be greater than 0
RT_STATIC floating rt_log(floating num, line_number line)
{
    if (!(num > 0)) {
        rt_fail(line, "Illegal quantity: LOG of $F, but the number must be greater than 0",
                num);
    }
    return log(num);
}


// EXP in 'line'. A result too large for a floating point number is an
// overflow, as on the C64, though the limit is much higher
RT_STATIC floating rt_exp(floating num, line_number line)
{
    floating result = exp(num);
    if (isinf(result)) {
        rt_fail(line, "Overflow: EXP of $F is too large", num);
    }
    return result;
}


// 'base' ^ 'power' in 'line'. As on the C64, a negative base needs a whole
// power, 0 to a negative power is a division by zero, and a result too
// large is an overflow
RT_STATIC floating rt_power(floating base, floating power, line_number line)
{
    if (base < 0 && power != floor(power)) {
        rt_fail(line, "Illegal quantity: $F ^ $F, a negative number to a power that is not "
                "whole", base, power);
    }
    if (base == 0 && power < 0) {
        rt_fail(line, "Division by zero: 0 ^ $F", power);
    }
    floating result = pow(base, power);
    if (isinf(result)) {
        rt_fail(line, "Overflow: $F ^ $F is too large", base, power);
    }
    return result;
}


// The string functions in 'line'. As elsewhere, the C64's limit of 255 on
// counts and positions is lifted, so only what has no meaning is an error


// A count or position of 'what', truncated. Only a negative one is an
// error; one past the string means its end, however large
static size_t rt_length(floating num, line_number line, const char* what)
{
    if (num < 0) {
        rt_fail(line, "Illegal quantity: the number of $Z is $F, but must not be negative",
                what, num);
    }
    return num < (floating)SIZE_MAX ? (size_t)num : SIZE_MAX;
}


// ASC: the code point of the first character. As on the C64, the string
// must not be empty
RT_STATIC floating rt_asc(bstring str, line_number line)
{
    if (bstr_len(str) == 0) {
        rt_fail(line, "Illegal quantity: ASC of an empty string");
    }
    return (floating)bstr_at(str, 0);
}


// CHR$: the character of a code point, truncated, which must be one that
// Unicode allows in a string
RT_STATIC bstring rt_chr(floating num, line_number line)
{
    if (!(num >= 0 && num < (floating)MAX_CODEPOINT + 1)
        || (num >= 0xD800 && num < 0xE000)) {
        rt_fail(line, "Illegal quantity: CHR$$ of $F, which is not a code point of Unicode",
                num);
    }
    return bstr_from_codepoint((codepoint)num);
}


// LEFT$ and RIGHT$: the count is truncated and must not be negative
RT_STATIC bstring rt_left(bstring str, floating count, line_number line)
{
    return bstr_left(str, rt_length(count, line, "LEFT$"));
}


RT_STATIC bstring rt_right(bstring str, floating count, line_number line)
{
    return bstr_right(str, rt_length(count, line, "RIGHT$"));
}


// MID$ with a start, counted from 1, and a count, or with 'all' the rest of
// the string, when MID$ has no count. As on the C64, the start must be at
// least 1
RT_STATIC bstring rt_mid(bstring str, floating start, floating count, int all,
                         line_number line)
{
    if (start < 1) {
        rt_fail(line, "Illegal quantity: the start of MID$$ is $F, but must be at least 1",
                start);
    }
    size_t from = rt_length(start, line, "MID$") - 1;
    size_t n = all ? SIZE_MAX : rt_length(count, line, "MID$");
    return bstr_mid(str, from, n);
}


// VAL: a number too large is an overflow, as on the C64
RT_STATIC floating rt_val(bstring str, line_number line)
{
    floating value = bstr_val(str);
    if (isinf(value)) {
        rt_fail(line, "Overflow: VAL of $B is too large", str);
    }
    return value;
}


// FN 'name' called in 'line' before any DEF FN of it has been run, or after
// CLR, which forgets the functions, as the C64 does
NORETURN RT_STATIC void rt_undefined_fn(const char* name, line_number line)
{
    rt_fail(line, "Undef'd function: FN $Z is called, but no DEF FN $Z has been run",
            name, name);
}


// SGN
RT_STATIC floating rt_sgn(floating num)
{
    return (floating)((num > 0) - (num < 0));
}
