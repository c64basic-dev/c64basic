# c64

A modern implementation of classic Microsoft BASIC, with Commodore 64 BASIC as
the reference.

## Goals

- Run the same programs as Commodore 64 BASIC, with modern types: 64-bit
  integers, 64-bit `double` and Unicode strings, and without the small limits
  of the original, such as on string length. Exact emulation is not a goal;
  details such as rounding in `PRINT` may differ. So may the form of large
  numbers: an integer is printed with all its digits, where the C64 prints
  a number of more than 9 digits in exponent form (`1E+10`).
- Support what BASIC programs commonly use beyond the language itself, such as
  moving the cursor and clearing the screen, which programs do through `PRINT`
  of control characters and `POKE` to specific addresses. Less common things,
  such as machine code started with `SYS` and calls through the KERNAL jump
  table (`$FFD2` and so on), may be supported for fun. The original ROMs do
  not come with the project (`doc/environment.txt`): BASIC and the KERNAL
  are all BRK, and the character set is our own font.
- Errors: a program stops where it would stop on a Commodore 64 (division by
  zero, overflow, illegal quantity and so on); infinity and NaN never reach the
  program. The messages need not resemble the C64's, which were limited by the
  ROM; make them as informative as possible: what went wrong and where (line
  and position, or the expression), the values involved, and variable names as
  the program wrote them. Problems that can be found before the program runs,
  such as `GOTO` to a line that does not exist, are reported as warnings
  before it starts. The compiler includes the run-time checks by default;
  an option is to leave them out, for speed.
- Speed: the aim is to run BASIC programs up to a million times faster than a
  real Commodore 64. Performance matters in `runtime` and in the code the BASIC
  compiler generates; there, prefer fast paths for the common case (ASCII,
  small integers) and keep per-operation overhead low. It does not matter in
  `standalone`, `common`, `tools` or `testing`, where clarity wins.

## Language

- Everything in the project is written in English: code, identifiers, comments,
  file names, documentation, commit messages and test output.
- Conversation with Martin is primarily in Danish. That never carries over into
  the files.

## Layout

- `include/` - public headers: one `<module>.h` per module, with any further
  public headers of the module in `include/<module>/`.
- `src/<module>/` - sources and private headers of a module. The modules are
  `standalone`, `testing`, `common`, `tools`, `runtime`, `ast`, `parser` and
  `analysis`.
- Files with the same name in different modules have the same purpose, such
  as `init.c`, `error.c` and `types.h`. A file in `common` with the same name
  as one in `runtime`, such as `char.h`, `chars.h` and `cmdline.h`, extends it
  and works on the same kind of data; it is in `common` only to keep `runtime`
  small. Do not give a file the name of a file with another purpose in
  another module.
- `src/runtime/chargen.txt` - the character set in readable form, our own
  font from unscii-8, which is in the public domain, input to the `runtime`
  build. The original ROMs of the C64 are not in the project; BASIC and the
  KERNAL are all BRK, made by `memory_init()`. A module keeps its own input
  files under `src/<module>/`, binary or not.
- `out/<compiler>/` - build output only: programs in `bin/`, libraries in
  `lib/`, objects in one directory per module, generated sources in
  `src/<module>/`, and files written by tests in `test/`. Never edit or
  commit anything in it.
- `doc/` - the documentation for users of the project, and nothing else
  (see Documentation).
- `bas/` - BASIC programs for testing and measuring, one subdirectory per
  source or purpose, each with an `about.txt` saying what the programs are and
  where they come from: `ahl/` (BASIC Computer Games), `rugg-feldman/`
  (speed benchmarks with Commodore 64 times), `bench/` (benchmarks that print
  their results), `renum/` (tests of `c64renum`: a program, its `.out`,
  `.args` and `.err`) and `tests/` (whole programs that test the compiler, with
  expected output, named after what they test, the area first, as
  `flow-for.bas` or `opt-stack.bas`; they began as milestones). Each test
  starts with REM lines numbered from 1 that say what it tests, the last
  `VICE: SAME`, `VICE: NOT CHECKED` or `VICE: DIFFERS`: whether its output
  is that of a C64; see `bas/tests/about.txt`. A new test gets them too,
  with NOT CHECKED until Martin has run it in VICE. `bas/tests/vice.py`
  checks tests in VICE automatically (x64sc, petcat, c1541; Linux only),
  and `--mark` sets SAME. VICE of Debian comes without what it needs to
  run as a C64 and a 1541, and the project has none of it; the beginning of
  `vice.py` says how VICE gets it (`--roms DIR`, `--dos1541 FILE`). A test
  that is DIFFERS
  says why in the REM line before.
- `claude/` - Claude's own work: drafts, alternative implementations and
  experiments. Not part of the build, though parts of it may come under version
  control.
- `Makefile` - the single source of truth for how things are built. Built-in
  rules and variables are switched off, so make never falls back on `cc` or a
  rule that is not written in the Makefile.
- `compile_flags.txt` - flags for clangd. Keep in sync with the clang flags in
  the Makefile.
- `.clangd` - clangd adjustments on top of `compile_flags.txt`: silences
  `-Wunused-function` in headers, which clangd analyzes on their own, and
  unused-include warnings in `include/<module>.h`, which only gathers the
  public headers of the module, and reports symbols used without including
  the header that declares them.
- `.vscode/` - VSCodium tasks and debug configurations (clangd + CodeLLDB).

## Documentation

How the language and programs behave for the user is documented in plain text
files in `doc/`, not in this file, which is about working on the project.
`README` at the top is the entry point: a short introduction that sends the
reader to `doc/project.txt`, and a line on each file of `doc/`; keep it in
step when a file comes or goes. `COPYING` is the text of the GNU General
Public License, version 3; the project is GPLv3 or later, and the runtime
(`src/runtime/`, `src/compiler/support/` and generated code) has the
runtime exception of `doc/license.txt`, like GCC's, so the programs
`c64basicc` makes may be distributed under any terms. The notice at the
top of `src/runtime/features.h` must stay first in the runtime, as it is
what every generated C program begins with.

- `doc/project.txt` - Martin's introduction to the project: its goal, what
  it is and is not, and why it was made. The first chapter of the manual.
  Fix spelling and plain grammar errors in Martin's texts when found, but
  keep his wording and style.
- `doc/development.txt` - how the project is built and tested, and the
  tools that takes: make, the compilers, the commands the rules run, xwin,
  MinGW, VICE for `bas/tests/vice.py`, and the editor. Update it when the
  build comes to need something new. How to build with make is in
  `doc/compiling.txt`, not here.
- `doc/compiling.txt` - how to use make and the Makefile: the targets,
  building parts and single files, running single tests, the variables
  (`COMPILER`, `IF_DEBUG`, `OUT`, `HOST` and the rest) and how the
  Makefile is made. Update it when a target or variable comes, goes or
  changes.
- `doc/collaboration.txt` - Claude's assessment of Martin and of the
  collaboration, his question and the answer translated from Danish; a
  record, not to be updated as the project goes on.
- `doc/distrib.txt` - the README of a binary distribution (`make distrib`),
  not a chapter of the manual; it speaks of the distribution's own `bin/`,
  `doc/` and `bas/`.
- `doc/license.txt` - the license (GPLv3 or later), the runtime exception
  for the programs the compiler makes, which hold the runtime, and the material
  from elsewhere (unscii-8, `bas/ahl`, `bas/rugg-feldman`). The last
  chapter of the manual.
- `doc/filenames.txt` - how `LOAD` understands and finds file names: CBM names
  and native paths, suffixes, extensions and the search order, and LOAD
  into the memory (`LOAD "NAME",8,1`).
- `doc/petscii.txt` - how control codes are written in strings (`{CLR}` and
  so on) and what they become.
- `doc/devices.txt` - the devices (keyboard, screen, printer) and how OPEN,
  CLOSE, PRINT#, INPUT#, GET# and CMD use them; disk files are not there yet.
- `doc/disk.txt` - how disk drives work, devices 8 to 15 given with
  --disk: the kinds of disk, file types and contents, the 1541 commands,
  ST and the native file system.
- `doc/keyboard.txt` - how INPUT and GET read standard input, which may be a
  terminal, a file or a pipe, and what a programmer should know about it.
- `doc/screen.txt` - how PRINT shows output on standard output, and what
  the control codes do on a terminal and in a file or pipe; screen mode
  and the screen memory.
- `doc/memory.txt` - what PEEK and POKE reach: RAM, ROM and I/O, and the
  processor port that chooses between them.
- `doc/pipes.txt` - programs as tools in a shell pipe: the end of the input,
  how to read lines, and output to a file or pipe.
- `doc/arguments.txt` - how a program gets the
  arguments of its command line in AR% and AR$(), and the options of the
  runtime that every program takes (`--keep-case`, `--stopwatch`), which
  `rt_init()` takes out wherever they are before `--`, passing all else,
  `--` included, to the program. Update it when `rt_init()` gets an
  option; keep them few and long, as each one is a word the program can
  never get before `--`.
- `doc/tools.txt` - the tools for users besides the compiler: `c64renum`.
- `doc/system.txt` - our own SYSTEM and ENV$: a command for the shell of
  the system, its exit status in ST, and the variables of the environment.
- `doc/unsupported.txt` - what this BASIC does not do, by choice or not yet:
  our own limits, where `doc/limits.txt` is about those of the C64. Update
  it whenever something is left out, or comes in.
- `doc/environment.txt` - how much of the C64 around a program there is
  (screen, keyboard, memory, devices), and what is left out of it by
  choice, such as the printer as a file, REL files, the tape and RS-232;
  the goal is to compile original BASIC, and the C64 itself is there as
  far as practical programs need, not exactly as in VICE. Update it when
  a part of the C64 comes in or is left out.
- `doc/limits.txt` - the limits of the C64, how each is handled (most are
  lifted, as no working program depends on them) and what that means for a
  program. Update it whenever a limit is handled or changed.
- `doc/optimizing.txt` - what the compiler optimizes and what it leaves to
  the C compiler, and that optimizing never changes what a program does,
  errors included. Update it when an optimization changes what it says.

When a change affects documented behaviour, update the file in `doc/` with it.
When a new area of behaviour is settled, give it a file of its own there.
Everything in `doc/` is public; temporary notes go in the root of the
project instead.

`make manual` makes the files in `doc/` into a manual of HTML pages in
`out/manual/`, with `txt2html` (`standalone`): a page of contents and a page
for each file, in the order the Makefile lists them (a new file must be added
there). It only needs the conventions the files already follow: the title
underlined with `=`, sections underlined with `-`, paragraphs at the left
margin, which flow, and everything else, such as indented examples, set as
written. Labelled items such as `C64:`, `Here:` and `Means:` in
`doc/limits.txt` become a list, and a name such as `limits.txt` a link. It
warns about an underline of the wrong length.

## Build and test

- `make` - build everything (debug build by default).
- `make test` - build and run all test drivers.
- `make matrix` - run `test` for every compiler whose programs can run here and
  `all` for the rest.
- `make again` - clean and build.
- `make clean` - remove `out/`.
- `make manual` - the manual in `out/manual/`.
- `make distrib` - a binary distribution in `out/distrib/`: release build of
  `c64basicc` and `c64renum` in `bin/`, the manual in `doc/`, BASIC programs
  in `bas/`, `README.txt` from `doc/distrib.txt` and `COPYING.txt`; `VERSION`
  is in the Makefile. Beside it the sources of `HEAD` by `git archive`, as
  `c64basic-<version>-src.tar.gz` and `.zip`; `.gitattributes` marks what is
  left out (`export-ignore`: `d64/`, `util/`).
- More targets and the variables: `doc/compiling.txt`.

`COMPILER` selects the toolchain: `clang` (default outside Windows), `clang++`,
`gcc`, `gcc++`, `tcc`, `msc` (default on Windows) or `msc++`. Outside Windows
the `msc` family cross-compiles with clang-cl against the Microsoft CRT and
Windows SDK fetched by xwin into `~/xwin`; those programs are built but not run.

## Portability

Portability is a primary goal, and problems should show up as early as
possible. The same `.c` files are compiled as C (C99; C17 with `msc`) and as
C++ (C++11; C++17 with `msc++`), so stay within the common subset and avoid
compiler extensions. In particular:

- No designated initializers, compound literals or variable-length arrays.
- No implicit conversion from `void*`; no `++` or `--` on a `bool`.
- Make narrowing conversions explicit with a cast.

Run `make matrix` before considering a change done.

The build is to need as few Unix tools on Windows as can be: the
Makefile's rules use GNU Make's own functions and the compilers where they
can, never `cat`, `seq`, `sed` and the like. They do run `mkdir -p` and
`rm`, the tests `touch` and `cmp`, and `make matrix` a POSIX shell, so on
Windows Cygwin or another set of Unix tools may be needed; this is
accepted (doc/development.txt). Do not add more. Automatic tests that need
more Unix tools may be left out on Windows, as the tests of the screen
are; ad-hoc tests and helper files may be Linux-only.

What goes beyond standard C is kept to a few places and listed here; add to
the list when adding more:

- `_WIN32` selects code for Windows. `stats.c` uses `<windows.h>` for its
  clocks (`QueryPerformanceCounter()`, `GetProcessTimes()`), and
  `test_runtime.c` for `Sleep()`. `fsys.h` defines `FSYS_MICROSOFT` to
  select Microsoft-family file names; that code is itself standard C.
- POSIX functions, made visible by `_POSIX_C_SOURCE` in
  `src/runtime/features.h`: `clock_gettime()` in `stats.c` (if
  `CLOCK_MONOTONIC` and `CLOCK_PROCESS_CPUTIME_ID` are missing, it falls
  back on standard `clock()`), and `nanosleep()` in `test_runtime.c`.
- The native file system under disks, `src/runtime/nativefs.c`: with
  POSIX, `stat()`, `lstat()`, `access()`, `opendir()`, `readdir()`,
  `statvfs()` and `getcwd()`; on Windows, `_stat()`, `_access()`,
  `_getcwd()`, `FindFirstFileA()` and `GetDiskFreeSpaceExA()` from
  `<windows.h>`. Every other file of disks is standard C.
- SYSTEM and ENV$, `src/runtime/system.c`: standard `system()` and
  `getenv()`, and on POSIX `WIFEXITED()` and `WEXITSTATUS()` from
  `<sys/wait.h>` for the exit status.
- `NORETURN` in `runtime/util.h` is C11 `_Noreturn` or C++11
  `[[noreturn]]` where available, and nothing in C99.
- `// IWYU pragma: keep`, `begin_exports` and `end_exports` are comments
  for clangd (include-what-you-use), not `#pragma` directives; compilers
  ignore them.
- With `msc`, the Makefile defines `_CRT_SECURE_NO_WARNINGS`, which stops
  Microsoft's warnings that standard functions such as `fopen()` are
  deprecated.

## Dependencies

The Makefile describes the modules as data, near the top, and derives the rest
with functions and a few generic rules:

- `LIBRARIES` lists the library modules, `MODULES` all modules.
- `USES.<module>` lists the modules a module uses directly, nearest first. What
  they use in turn follows from their own `USES`, so a module lists only its
  direct dependencies. Link order and header dependencies are derived from it.
- `TEST_USES.<module>` lists modules that only the test driver of a module
  uses, besides those in `USES`, such as `parser` for `analysis`, whose tests
  parse their programs rather than build trees by hand. `PROGRAM_USES.<module>`
  does the same for the other programs of the module, such as `parser` for
  `analyzeprg`. The library itself uses neither.
- `PROGRAMS.<module>` lists the sources of the module that have a `main()`. A
  new program must be added there. In `standalone` and `tools`, every source
  is a program, found by wildcard.
- Every other source of a library module, except `*.test.c`, goes into its
  library. Sources are found by wildcard.
- An object depends on all headers of its module (public and private), on the
  public headers of the modules it uses, directly or not, for tests and the
  test driver on those of `TEST_USES` and on `<testing.h>`, and for other
  programs on those of `PROGRAM_USES`.
- A program in a module is linked with the libraries of the module and of the
  modules it uses, in link order, and those of `PROGRAM_USES`. A test driver
  is instead linked with the tests of its module, the libraries of the module,
  of the modules it uses and of `TEST_USES`, and the `testing` library.
- A library is archived anew each time, so a member whose source is gone or
  renamed does not stay in it.
- Special cases are written as ordinary rules in the section of their module.
  Programs with rules of their own are listed in `SPECIAL`. A module can add
  objects, headers and compile flags with `OBJECTS.<module>`,
  `HEADERS.<module>` and `CFLAGS.<module>`.
- The generic rules use `.SECONDEXPANSION`, so a literal `$` in prerequisites
  written after it must be doubled.
- `.DELETE_ON_ERROR` removes a target whose recipe failed, so a half-written
  file is never taken as up to date.

The modules:

- `standalone` and `testing` depend on no other module.
- Each of `testing`, `common`, `runtime`, `ast`, `parser` and `analysis` is
  built into a library in `out/<compiler>/lib/`.
- `common` uses `runtime`, so programs that link `common` also link the
  `runtime` library after it.
- `ast` holds the syntax tree and uses `common` and `runtime`. The
  parameters of every statement and the arguments of every expression are
  described by tables in `src/ast/info.c` (see `<ast/info.h>`), the one
  place for them: the parser takes the types of built-in functions and
  simple statements from there, dumps take the names, and `ast_check_line()`
  and `ast_check_prog()` check a tree against them. Debug builds check
  every line the parser builds, and so does `parseprg`; a tree that fails is
  a bug. `ast` also holds the analysis that is not only for the compiler, in
  `<ast/resolve.h>`: `resolve_lines()` and `collect_data()` (it was meant
  for an interpreter too; the editor is left out, see below).
  The types that analysis fills in, such as `ast_symbol`, `ast_basic_block`
  and the `known` and `analysis` parts of nodes, are in `<ast/types.h>`, so `ast` can dump and
  free them without using the modules that fill them in. Analysis walks a program with `ast_visit_stmts()` and `ast_visit_expr()`,
  which take a `user` pointer for the state of the walk, as `ostream` does;
  what depends on the kind of statement is up to the caller.
- `parser` uses `ast`, `common` and `runtime`; `ast` never uses `parser`.
  Only for tests, `parser.parse.test_syntax` makes `!` (never valid in
  BASIC) an operand, the expression `e_test`, which nothing translates, so a
  test of what is "not supported" does not break when something is added.
  For each line, the parser also makes the text LIST shows
  (`ast_line.listing`), by lexing the line once more: keywords in full and
  in upper case (`?` is PRINT), names and numbers in upper case, strings,
  REM and DATA as written, and no spaces after the line number or at the
  end. The compiler, which does not use the parser, takes it from there.
  Besides its test driver, the module holds the programs `parseln`, which
  parses one line given on the command line, and `parseprg`, which loads and
  parses a whole program (`-a` runs the analysis in `ast` too) and dumps it.
- `analysis` holds the analysis that only the compiler needs, such as
  `resolve_variables()` and `build_cfg()`, and later the analysis of
  integers and strings. It uses `ast`, `common` and `runtime`, and its test
  driver and its programs also `parser`: `analyzeprg`, which loads a
  program, analyses it with warnings and dumps it, and `flow`, which loads a
  program and writes its control flow graph with `dump_cfg()`.
  `analysis_check_prog()` checks what it finds, after `ast_check_prog()`,
  and requires all of it to have been run. Warnings are optional
  (`resolve_variables(prog, warn)`), which was made for an editor. Warnings
  follow the order of the text, not the flow, so they can be for
  something that never happens.
- `build_cfg()` (`analysis/cfg.c`) divides a program into basic blocks:
  statements that always run together, entered only at the first and left
  only after the last, through edges of a kind such as `edge_goto` or
  `edge_loop` (`ast_basic_block` and `ast_edge` in `<ast/types.h>`). A block
  can span lines, and the body of IF is a block of its own. GOSUB is taken
  to return. Where NEXT and RETURN go is not known yet: those edges have no
  target and must go through a dispatch at run time, until an analysis of
  the FOR and GOSUB stack can resolve them. That analysis need not handle a
  stack that grows without bound, as with GOSUB in a loop without RETURN:
  the program crashes on the C64 too. `warn_gosubs()` (`analysis/gosub.c`)
  warns about each GOSUB that its subroutine can get back to without
  RETURN, along the edges except RUN and RETURN, and the compiler runs it
  with the other warnings. In debug mode (`-g`, `rt_debug()`) the stack
  stops at 1000 FOR and GOSUB. `analyse_stack()` (`analysis/stack.c`),
  which `build_cfg()` runs at its end, follows the stack of FOR and GOSUB
  as a set of up to 16 stacks of up to 32 frames for each block, beyond
  which it is not known. It writes `analysis.matches` of NEXT and RETURN,
  the FOR or GOSUB they may match, and `analysis.static_frame` of FOR whose
  frame the generated code need not keep: then FOR stores its limit and
  step in `b_limit_N` and `b_step_N` (N its block), and NEXT adds and
  compares inline, `rt_step()` and `rt_goes_on()` where it is not whole,
  and jumps straight back into the loop. RETURN with one GOSUB jumps after
  it without the dispatch, which is only written where it is used; if
  that GOSUB has a static frame too, neither calls `rt_gosub()` nor
  `rt_return()`. An element of an array of one or two dimensions uses
  `rt_elem1()`, `rt_elem2()` and their kin, with the indices as arguments
  and a fast way where the array is dimensioned and they are in bounds;
  `rt_elemi1()` and so on where the indices are C integers. The slow way,
  `rt_offset()`, is `RT_NOINLINE`, so the fast way stays small enough for
  the C compiler to copy into the program. bas/bench/ has benchmarks that
  print their results, so C compilers cannot leave out their work, and
  `bas/bench/run.sh` times them, beside the same programs written by hand
  in C (`NAME.c`) or, for strings, C++ (`NAME.cc`). `c64basicc -O0` (`compile_load()` with
  `optimize` false) leaves out `analyse_integers()` and forgets what
  `analyse_stack()` found, so the code keeps every check and frame; the
  tests in `bas/tests/` are run both ways (`.O0.ok`). A statement with more than one
  call of RND, or of FN that calls RND, computes them first into `b_n1`
  on, in the order of BASIC (`put_calls()`), as C computes operands and
  arguments in any order. `A$=A$+B$+...`, where what is added does
  not use A$, becomes `bstr_append()` of each (`put_append()`), which adds
  in place where A$ has room and no one else has it.
  `analyse_integers()` (`analysis/integers.c`)
  is the first step of optimizing: an interval analysis that finds which
  numeric variables, arrays and expressions only hold whole numbers, and
  between which bounds, for the whole program complex at once, as it shares
  its variables. It is flow-sensitive over the CFG: the ranges at the start
  of each block, narrowed on the edges of IF and NEXT, with RETURN going
  after the GOSUBs that `analyse_stack()` found, or if the stack is not
  known, whose subroutines reach it (`find_returns()`); NEXT likewise
  matches its FOR. Bounds are widened
  to thresholds (whole numbers in the program, one off) and then narrowed
  in rounds. IF narrows a variable compared alone or through X+C, X-C,
  C*X and X+X (`narrow_linear()`). The checks of a statement narrow what
  follows it (`learn_checks()`): a divisor is not 0, an index not
  negative. The shape of each array (whether it exists, and the bound of
  each index) has slots of its own after those of the variables
  (`shape_of`), for an array with the same number of indices in all the
  programs: none at the start and after CLR and RUN, where a use gives the
  bound 10, and DIM its bounds. The difference X-Y of each pair of
  scalars that the programs compare (as X+C1 to Y+C2), add or subtract
  has a slot after the shapes (`pairs`, at most `MAX_PAIRS`, none with a
  DEF FN parameter, which FN sets alone), and the sum X+Y one after all
  differences (`first_sum`): IF narrows them (`narrow_pair()`,
  `narrow_sum()`), X-Y and X+Y meet them (`known_difference()`,
  `known_sum()`, only of whole X and Y), and each write of X or Y sets
  them from the new ranges, met with what the value tells (`minus_var()`,
  `plus_var()`: X=X-G is the old X-Y minus G, Y=N-X makes X+Y N; both
  ways of A+B and A-B are tried, and what both tell kept, `either()`);
  NEXT adds the step (`set_var()`). Every write of a scalar must go
  through `set_var()`, or a difference or sum is wrong and a check is
  left out. A FOR with a limit of variables (Y+C, N-I: `added_vars()`)
  has a slot of the limit (`limit_slot`, after the shapes, before the
  pairs), set by FOR, with the pairs of its variable and the limit, and
  of the limit and each variable of it; NEXT narrows the variable minus
  the limit and goes through it to the differences and sums of the other
  pairs of the variable (`close_through()`). RETURN forgets the limit of
  each FOR that a subroutine may reach (`in_sub`), as an earlier entry of
  the same FOR, with another limit, may then be on the stack. Whole
  numbers of DATA are thresholds too, so a limit from READ stops
  widening. An element where the array surely exists
  and each index is from 0 to its smallest bound gets
  `analysis.in_bounds` (`within_bounds()`), and codegen finds it without a
  check (`put_element_within()`). A LET of a chain of + - * with more
  than one check of overflow, of what cannot fail (`errorless()`:
  numbers, variables, elements within their arrays, C integers), to a
  variable or an element within its array, is computed unchecked into a
  local `b_chain`, then `isfinite()`, and if not, computed again with
  every check (`put_chain()`, `generator.unchecked`). INT(A/B)
  of whole numbers is whole with bounds (`int_div()`). Where the program
  never comes, nothing is known. Numbers that are not whole get bounds
  too, widened by the rounding (`real()`) and kept within 1E300, which
  `known.number.real` holds: then + - * need no overflow check, and / none
  when its divisor is never 0 and its result has bounds. The results
  are `ast_symbol.known`, all the values a variable takes (0 and every
  value put into it, not the ranges at the blocks, which widening may
  have left wider), and
  `known.number.int_val` of the expressions. `codegen.c` uses them: a
  scalar float variable with both bounds is declared `integer` (still
  `b_f_X`, `whole_var()`), its FOR uses `rt_for_whole()` when the limit
  and step are whole with bounds too, which adds in integers without checks, + - * and comparisons of such values are done
  in C integers (`int_expr()`, `put_int_expr()`), + - * with bounds need no
  overflow check, and / by a whole number that excludes 0 needs no check
  for division by zero (`no_check()`). INT(A/B) and A/B=INT(A/B) of such
  values are done in integers (`int_quotient()`, `divisibility()`): `/` and
  `%`, or `rt_floor_div()` where a value may be negative. Everything within 2^53 is exact in
  both, so no result changes. A
  division, the power and functions such as RND are never whole, as the
  optimizer must never change a result (doc/limits.txt). Larger units of blocks, which
  the compiler may move into functions of their own, are to be called
  chunks.
- `compiler` holds the compiler. `generate_c()` (`codegen.c`) writes a
  program as C, and `compile.c` has the steps around it: load and analyse
  with warnings, write the C program (the prelude first, then the generated
  code) and run the C compiler on it. The program `c64basicc` compiles a
  program (options `-o`, `-g` for debugging with `#line` into the BASIC
  program, `-S` to stop after the C program, `-save-temps` to keep it,
  `--cc` for the C compiler, default `cc`), and with `-run` also runs it,
  passing on the arguments after the name. A program run once, by `-run` without `-o`, is
  made in a directory of its own in the temporary directory
  (`compile_temp_names()`, `io_make_temp_dir()`), and removed with it after
  the run, also after Ctrl-C, which `process_run()` lets stop only the
  program; it runs in the working directory. `compile_load()` also loads
  and analyses the programs that LOAD loads, each once by the path of its
  file, into `compiler.complex`, its program complex; a program with LOAD
  is generated by `generate_complex()`: the variables, `b_clr()` and
  `b_args()` are shared, each program is a function `b_runN()` with its own
  labels, which returns the index of the program it loads (`rt_load()`
  empties the stack), and what else is a program's own has its number in
  its name (`b_dataN`, `b_cN_1`, `b_fnN_F`); main() runs them in turn. A
  program without LOAD is generated as before. A compiled program takes the options of the runtime,
  `--stopwatch` and `--keep-case`, out of its command line before `--`;
  the rest, `--` included, is for the BASIC program. Other programs are run through
  `process_run()` in `common`,
  which quotes the arguments for the shell of the host. It uses `analysis`, `ast`, `common` and `runtime`, and
  its test driver and programs also `parser`. The prelude is the runtime and
  the run-time support for compiled programs in `src/compiler/support/`,
  joined by `amalgamate` and embedded by `bin2c`, so everything in it is
  static; the support code is never compiled on its own. The generated code
  is one `main()` with a label for every basic block that is jumped to, and
  a dispatch, a `switch` on the number of a block, for NEXT and RETURN; ON
  ... GOTO and ON ... GOSUB are a `switch` on the number from `rt_on()`.
  STOP ends the program as END does, after writing "Break in line N" to
  standard output, as the C64 writes BREAK on the screen. CLR and RUN call
  `b_clr()`, generated with the variables, which sets them to 0 and calls
  `rt_clr()`. CONT in a program goes on with itself for ever, as on the C64
  (`edge_cont`), with a warning from the parser. LIST writes its lines from
  the table `b_listing`, generated only when there is LIST, with
  `rt_list()`, each on a new line as on the C64, and ends the program; NEW
  ends it as END does, without a warning, as no one writes it by mistake.
  SAVE and VERIFY (`rt_save()`, `rt_verify()`) get `b_program`: the lines
  of `b_listing`, and the program as the C64 saves it, made while compiling
  by `petscii_crunch()` in common, the inverse of `petscii_decrunch()`, or
  the line it cannot be made for; `disk_open_program()` opens it as PRG or
  as text, as the name says (doc/disk.txt).
  Control codes in strings are listed in braces, such as {CLR}, where the
  C64 shows reverse characters. INPUT is a loop with `rt_input()` as its
  condition, which writes the prompt and reads a line; `rt_input_number()`
  and `rt_input_string()` take each field into `b_n` or `b_s`, which then
  goes to the variable or element. A field that cannot be read (REDO FROM
  START) goes round the loop again, and an empty first line ends it,
  leaving the variables as they were, as on the C64; after "?? " an empty
  line is an empty field. How a line is split into fields is in the runtime
  (`input.c`). Input is read from an
  `istream` (`istream.h`), as output is written to an `ostream`; it gives
  bytes, the end, or nothing yet when asked not to wait, and is told
  whether a key or a line is wanted. `std_input` is the keyboard
  (`keyboard.c`), which is standard input, and when that is not a terminal, the lines read are written to
  the output, so it looks as on the screen. GET is `rt_get_string()` or
  `rt_get_number()` for each variable; from a terminal, the runtime turns
  off its line editing and echo at the first GET, so GET never waits, and
  turns them on again for INPUT, at the end of the program and on Ctrl-C.
  From a terminal, `keyboard_get()` makes a to z capitals, unless
  --keep-case, and turns the escape sequences of the cursor and function
  keys into the codes of the C64 (`keyboard_escape_code()`), for GET only.
  `keyboard_tick()` moves keys typed into the keyboard buffer at 631, as
  the C64 does 60 times a second, for WAIT; `keyboard_held()` does it for
  PEEK and WAIT of 197, the key held down, which `rt_look()` in the support
  code finds out before each look.
  GET does not wait on a terminal, and at most a millisecond on a pipe
  (`poll()`), so a loop on GET does not keep a processor busy. When
  standard input ends, INPUT gets an empty line and GET no key, and ST
  gets 64, so
  programs can read files and pipes to their end. PRINT, PRINT# and CMD
  write to `rt_out`, which is standard output unless CMD or PRINT# sets
  it to a file; the logical files of OPEN are a table of 256 in the
  support code, which knows the keyboard (0), the screen (3) and the
  printer (4), both of the latter on standard output for now, and sends
  the disks (8 to 15) to the runtime. `std_output` is the screen
  (`screen.c`): `emit()` in `ostream.c` hands it the control codes of the
  C64, from 0 to 31 and the two UTF-8 bytes of 128 to 159, and everything
  else takes the usual fast path. On a terminal the codes become ANSI
  escape sequences, otherwise they are left out; the column follows them
  either way. The first {CLR} on a terminal turns on screen mode
  (`OSTREAM_FULL`): every byte goes to `screen_byte()`, onto a 40 by 25
  screen with the logical lines of the C64 in `runtime.screen`, which
  `screen_show()` draws in the alternate screen, sending only what has
  changed, before the keyboard is read and every 20 ms. INPUT then edits
  its line on that screen (`keyboard_edit_line()`). At the end the last
  screen is written as lines. POKE and PEEK go to `memory.c`: 16 banks
  of 4 KB in `peek_banks` and `poke_banks`, each a pointer to RAM or ROM,
  or a function for the I/O at $D000 and for writes to $0000-$0FFF (the
  processor port, which maps the banks, and the screen memory). The
  screen memory holds screen codes and the colour memory colours, as on
  the C64; the screen shows them through the PETSCII tables of
  `runtime/petscii.c`, which the common module uses too, with a side
  table for characters PRINT wrote that have no screen code. ST is the
  byte at 144, and the runtime keeps other state where the KERNAL keeps
  it, so programs and later machine code share it: the cursor at 211/214,
  reverse at 199, the colour of text at 646, the rows of the logical lines
  at 217-241 and the keyboard buffer at 198/631. Writes there go through
  the handler of $0000-$0FFF, which tells the screen or the keyboard.
  SYS (`rt_sys`) runs machine code on the 6510 of `cpu.c` (the documented
  NMOS instructions, decimal mode, no interrupts, no cycles), which goes
  through the same banks; `cpu_call()` pushes a return to `CPU_RETURN`
  ($E14F, where SYS returns to BASIC on the C64) and runs until the PC is
  there, BRK or an undocumented opcode. Before an instruction where a ROM
  is seen at $A000-$FFFF (`memory_rom_at()`), it asks `cpu_state.trap`,
  which `rt_sys()` sets to `rt_kernal_trap()` in the support code: the
  KERNAL's jump table and some routines are done in C and return as RTS
  does (`cpu_trap_return`), or end the program (`cpu_trap_end`); the
  KERNAL's channels are `rt.k_in`/`rt.k_out`, files of `rt.files`.
  `--roms` reads the three ROMs in `compile_write_c()`, `put_roms_data()`
  puts them in the program and `rt_roms()` into the memory
  (`memory_roms()`); `bas/tests/machine-roms` has ROMs of its own, as the
  tests must not need the original ones.
  LOAD with a secondary address that is not the constant 0
  (`codegen_load_to_memory()`) loads into the memory while the program
  runs: `rt_load_memory()` reads the file from the disk with
  `rt_load_into()`, which LOAD of the KERNAL (`rt_k_load()`) uses too, and
  the program complex then starts the program itself again. SYS and USR
  set up the disks, as OPEN does, since machine code may use them.
  `rt_basic_trap()` does some routines of BASIC on FAC1 ($61-$66), which
  USR (`rt_usr`) fills with its argument and reads back. The
  BASIC tests list their machine code as REM lines above the DATA. Tests list the machine code as a
  monitor does (`cpu.test.c`). It was checked once, outside the tests,
  with Klaus Dormann's 6502 functional test, and decimal mode against
  VICE with all ADC and SBC operands.
  WAIT (`rt_wait`) looks at the memory once a jiffy, and in between
  `keyboard_tick()` moves keys typed into the buffer at 631, as the
  KERNAL does 60 times a second. `terminal.c` sets back the keyboard and the screen at exit
  and on SIGINT and SIGTERM. INPUT# and GET# read from `rt_in`,
  the keyboard or a channel of a disk, through the same runtime as INPUT
  and GET. From a terminal, a to z become capitals, unless --keep-case
  (`keyboard.c`). Disks are in three layers in the runtime (see
  doc/disk.txt for how they behave):
  the C64 layer (`disk.c`), what a program sees of a 1541 and of the
  serial I/O of the KERNAL: channels, names, the command and error
  channel, ST with a character read ahead, and closing all files at the
  end (`atexit()`); the drive interface (`drive.h`), all the C64 layer
  knows of a disk, which moves characters, not bytes, and gives errors as
  codes of the 1541; and a backend for each kind of disk behind it, for
  now only a directory (`dirdrive.c`), which tells text from bytes, and
  keeps the rules for the native file system. It works on a file system
  of `dirfs.h`: the native one (`nativefs.c`, the only place with calls
  of the system for disks), or one in the memory (`memfs.c`), which an
  embedded disk is (`mem_drive_new()`), so both keep the same rules; a
  failure there sets errno, as the native one does. `--disk=D:DIR,embed`
  makes the compiler write the files of DIR into the program as arrays of
  `drive_static_file` (`put_embedded()` in codegen.c), which `memfs.c`
  reads where they are until a file is changed; `,ro` and `,rw` set
  `dir_drive.read_only`, which refuses every change with 26. An embedded
  .d64 image is another backend (`imgdrive.c`), as its names follow the
  1541, not the native file system: the compiler reads the image with
  `d64_read()` (`d64.c`, in the runtime, as a .d64 at run time is to use
  it too) and writes its files as a `drive_image` (`put_embedded_image()`),
  in the order of its directory, with its name, ID and blocks free. A
  .d64 image at run time is a third backend (`d64drive.c`), which works
  on the sectors of the image, changes only what it must, and writes the
  image again whenever it changes. The directory,
  "$", is in two parts: a backend gives its files as `drive_directory`
  (`drive_ops.directory`, freed and sorted by `drive.c`), each by the name
  a program opens it by, and the C64 layer makes the listing of a 1541
  from it, with the patterns and the type, as characters the channel
  reads (`disk_channel.listing`), so a .d64 later only gives its files. A channel is an
  `ostream` and an `istream`; its `ostream` ends a line with CR
  (`ostream.newline`), so a CHR$(10) written is not taken for one, and
  its `istream` is not a keyboard (`istream.keyboard`), so its bytes come
  as they are. Names are parsed by the runtime (`filespec.c`), for LOAD
  as for the disk. `--disk=DEVICE:PATH` of c64basicc makes the program
  call `rt_disk()` when it starts, if it has OPEN; without it, device 8
  is ".". AND, OR and NOT round
  down, as on the C64, but to 64-bit integers, not 16-bit ones; of
  comparisons (only -1 or 0) they are `&`, `|` and `!` in C, otherwise
  `rt_and()`, `rt_or()` and `rt_not()`. SQR, LOG, EXP and `^` are
  `rt_sqr()`, `rt_log()`, `rt_exp()` and `rt_power()`, which stop with an
  error where the C64 does, rather than let NaN or infinity through; the
  other mathematical functions are those of C. For the same reason `+ - *
  /` are `rt_add()`, `rt_sub()`, `rt_mul()` and `rt_div()`, which stop at
  overflow (an infinite result) and division by zero, and NEXT checks its
  addition; a number in the program too large to read is a parse error.
  These checks are always made for now; an option to leave them out, as
  for a release build, is to come. RND is `rnd_basic()` in the runtime
  (`rnd.c`): xoshiro256**, not the C64's
  generator, but every run starts at the same seed, RND(-x) seeds from x
  and RND(0) from the clock, as on the C64. The comma, TAB( and SPC( of
  PRINT write spaces (`print_comma()`, `print_tab()` and `print_spc()` in
  the runtime), where the C64 moves the cursor right; POS is the column and
  FRE a fixed 2^29. Limits that are only details of the C64, which no
  program that works on it depends on, are lifted: the numbers of ON, TAB(
  and SPC( may be above 255 (only a negative one is an error), as AND, OR
  and NOT use 64 bits. A real byte, as for POKE, keeps its limit. Arrays
  of floating point numbers are `rt_array` (`b_a_NAME`), with the number of
  dimensions of their first use; DIM is `rt_dim()`, and an element
  `rt_elem()`, which dimensions the array with 10 at its first use and
  checks the indices; LET takes the element before computing the value, so
  errors come in the C64's order. An array used with different numbers of
  indices (right on the C64 with CLR in between) is not supported yet.
  Strings are bstrings: variables `b_s_NAME`, arrays `b_as_NAME` (an
  `rt_array` of bstrings), literals constants `b_c_N` made at the start,
  with their {CLR} codes translated. An expression that gives a new
  string is computed into a temporary `b_tN` in a block before the C
  statement that uses it, and released after it (`hoist()`,
  `open_temps()` and `close_temps()`); LET hands such a string on to the
  variable instead. IF and ON with temporaries compute their condition or
  number into `b_true` or `b_value` first, so the temporaries are released
  before the jump. Each item of PRINT is a statement of its own. Programs
  without strings get no such blocks. AND and OR of truths cast both sides
  to int, which tells clang that `&` and `|` are meant. Integer variables
  are `integer` (`b_i_NAME`, 64 bits) and integer arrays `rt_array` of
  them (`b_ai_NAME`); a value assigned to them is rounded down by
  `rt_integer()`, as on the C64, and they are read as floating point
  numbers. FOR and NEXT allow them (`rt_for_int()`), unlike the C64; the
  parser warns of a STEP written with a fraction for one. Each DEF FN is a
  C function `b_fn_NAME_N`, written before `main()`, which sets the
  parameter variable for the call and puts it back; running the DEF sets
  `b_fd_NAME` to N, and FN calls `b_fn_NAME()`, which calls that one or
  stops with "Undef'd function"; CLR sets `b_fd_NAME` to 0. `<=>` computes
  both sides and gives -1. The items of DATA are a table `b_data` of
  `rt_data_item`, given to `rt_data()` at the start; READ takes them with
  `rt_read_number()` and `rt_read_string()`, and RESTORE and CLR start
  again. TI, TI$ and ST are reserved variables: the parser makes them the
  expressions `e_TI`, `e_TI_dollar` and `e_ST` (also by a longer name, as
  only two characters count), and only TI$ can be set: by LET, and by READ,
  INPUT and GET as on the C64 (`put_store()`). The clock
  is in the runtime (`clock.c`); it starts at
  the local time of day, not at 0 as the C64 does at power on, and setting
  TI$ moves only the program's clock. The compiler makes up names that begin with `b_` (`b_f_NAME` for a floating
  point variable, `b_B<n>` for the label of block n as in `flow`), the
  support code uses `rt_`, and nothing in the runtime or the support code may
  define a global name or a macro that begins with `b_`. What cannot be
  compiled yet is an error: "... is not supported by the compiler yet". A
  number variable that only `main()` uses (not a program complex, not in a
  DEF FN, not the count of `--args`) is local to `main()` (`is_local()`), and
  CLR sets it there; a static one, of the C type of an element of an array,
  could be changed by a store into the array, so clang reloaded it after each.
  The buffers of `generate_c()` are kept in `compiler_globals`, so an error that
  goes on at `common.on_error` leaks nothing.
- `make bastests`, part of `make test` for C compilers, compiles every
  program in `bas/tests/` that has a file of its expected output
  (`.out`) with `c64basicc` and then with the C compiler, with warnings as
  errors, runs it and compares its output. A program that is to stop with an
  error also has a file of what it writes to standard error (`.err`); it must
  then fail, and that is compared too. Generated programs are C only and
  need the math library (`-lm`). A program with a file of what the terminal
  is to show (`.screen`) runs instead under `ptyrun` (`standalone`), in a
  pseudo-terminal of 25 by 40, which types the keys of its `.keys` file and
  writes what the terminal shows: the last alternate screen, the normal
  screen, their colours if the `.screen` file has them, and whether the
  terminal was left as it was found. That is compared. These are left out
  on Windows, which has no pseudo-terminals, and for C++ compilers. To
  write a `.screen` file, run `ptyrun` by hand, look at what it writes,
  and keep it.
- `standalone` holds small, independent programs, one per `.c` file, that
  use no other module: tools that run during the build, such as `bin2c`,
  `amalgamate` and `chargen`, `txt2html` for the manual, and tools meant to be run by hand
  while developing. As they
  need nothing else, they can be built and run before any library, also by
  `HOST`.
- `tools` holds small programs for users, one per `.c` file, that use
  `parser`, `ast` and `common`: `c64renum` renumbers a program, rewriting
  the line numbers that the lexer takes as such (`t_line_number`, after
  GOTO, GOSUB, THEN, RUN and LIST) in the text of each line, so the rest
  is kept as it is (doc/tools.txt). Its tests are in `bas/renum/`
  (`make renumtests`).
- The `runtime` library must stay usable on its own, without any other module.
  Only its test driver uses `testing`; `runtime` does not use `common`.
- Test code (`*.test.c`) is linked into test drivers only, never into a
  library.
- `test_rtlink` is linked from the objects of the `runtime` library and nothing
  else, so the build fails if the runtime depends on another module
  (`SPECIAL`).
- Building `runtime` needs `chargen` and `bin2c` to run first: `chargen`
  builds `out/<compiler>/src/runtime/chargen.rom` from
  `src/runtime/chargen.txt`, and `bin2c` turns it into
  `out/<compiler>/src/runtime/roms.c` and `roms.h`, which are compiled into
  the library. That is a build-time dependency only.
- New modules follow the same pattern, possibly split into smaller
  modules, as the compiler (`compiler`, program `c64basicc`), which holds
  the code generation and uses `analysis` and `parser`. Programs that only
  serve to try out a module, such as `parseln` and `parseprg`, stay in that
  module.
- There is no editor and no interpreter, by choice (doc/unsupported.txt):
  a C64-like environment for typing, running and debugging programs was
  planned, and some of the design still shows it, such as
  `common.interactive` and `msg_source()`, but it is not to come. A tool
  such as `c64renum` for RENUMBER does.
- The compiler takes the direct way: a BASIC number becomes a C variable,
  and an expression a C expression, with `runtime` called only for what
  cannot be written directly, often through `static inline` functions.
  `runtime` holds the state of running a program, such as output and the
  screen, but not variables, which are C variables in a compiled program. Everything
  specific to the C64, such as the screen, control codes and `POKE` to
  special addresses, is in `runtime`, which stays one module if possible.
- Order of work: code generation comes first, so there is something to run
  as early as possible, before arrays and perhaps strings. The first goal is
  floating point, `PRINT` and the basic flow control, with integers later
  (now `bas/tests/`).
  A numeric variable becomes an integer when every value it is ever given
  is one. Integer arithmetic is checked for overflow (in standard C) as one
  of the run-time checks; without them, overflow gives whatever C gives.
- The compiler is to embed the source of `runtime` in the C it generates,
  everything `static`, and leave unused parts to the C compiler: there is
  no selection of parts such as `NEED_<PART>` macros. The `standalone` tool
  `amalgamate` generates that source as one file,
  `out/<compiler>/src/runtime/runtime.c`: it
  copies the sources in the order given and puts each header of the project
  in place of the first `#include` of it, so the order follows from the
  includes and is controlled by the tool, not by the preprocessor. Other
  includes, such as of standard headers, are kept. Include guards are
  harmless there. A feature test macro such as `_POSIX_C_SOURCE` must be
  defined before the first standard header of the whole file, which
  `amalgamate` checks. They are defined in the private header
  `src/runtime/features.h`, which is given to `amalgamate` as the first
  file. To keep unused parts removable, nothing should refer to all parts
  at once, such as an `init_runtime()` that sets up everything.
- `test_rtstatic` checks the generated file (`SPECIAL`): it is compiled
  twice with warnings as errors (`CC.STRICT`, which allows unused functions
  and variables), and both copies are linked into one program, which fails
  if the file defines any external name. The file is C only, so with a C++
  compiler the test is built without it and checks nothing.
- Rules that follow for `runtime`, checked by `test_rtstatic`:
  - A function or variable that is not `static` is declared in a header
    with `RT_EXTERN`, which is `extern`, but `static` in the generated file.
  - It is defined with `RT_STATIC`, which is nothing, but `static` in the
    generated file. For a function C would give the definition the linkage
    of its declaration anyway, but `RT_STATIC` shows it in the source. No
    test checks that a function definition has it, so Claude checks it when
    changing `runtime`: every function or variable declared with
    `RT_EXTERN` is defined with `RT_STATIC`.
  - `static inline` functions in headers are left as they are.
  - The compiled file then defines no external names.
  - An array declared in a header has a size.
  - `runtime` has no `main()`.
  - A macro defined in a source file is not `#undef`'ed, so two such macros
    with the same name, or one that matches a name in a later file, is an
    error the test finds.
  - The generated file is C only: a `static const` variable declared
    without its value is not allowed in C++.

  The test need only catch everything with `clang`, the compiler used for
  development. `RT_EXTERN` and `RT_STATIC` are defined in `runtime/util.h`,
  which a header that uses them includes. `bin2c` takes the two macros with
  `-e RT_EXTERN -d RT_STATIC`.
- The `standalone` programs that run during the build come from `HOST`: the
  selected compiler, or `clang` when the `msc` family is cross-compiled. They
  are then built in `out/clang/` on demand.

## Command lines

- Programs describe their options in a table of `cmdline_opt` with a
  `cmdline_spec` (`common/cmdline.h`) and take them with `cmdline_take()`,
  so `--help` and the usage come from the same place. Every program of the
  project has
  `--help`. A wrong command line gives an error with the usage
  (`cmdline_bad()`), or names the bad option and points to `--help`.
- Options of one letter are written with one `-` (`-o`, `-g`, `-S`), others
  with two (`--cc`, `--stopwatch`, `--help`). Options that the C compiler
  has keep its spelling, as `-save-temps` (also `--save-temps`) and `-run`
  (as in tcc). A long option may have its argument after `=`.
- Compiled programs cannot use `common`, so the run-time support in
  `src/compiler/support/` reads its few options itself, in the same style,
  and so do the programs in `standalone`. Those are meant to be useful
  outside the project too, so their `--help` explains enough for someone who
  has never seen the project, with an example.


## Testing

- Each library module `foo` has a test driver `src/foo/test_foo.c` with its own
  `main()`.
- The tests for `src/foo/bar.c` are in `src/foo/bar.test.c`, and are declared
  in `src/foo/test_foo.h`.
- The driver is linked from its own object, all `*.test.c` objects of the
  module, and the libraries it needs.
- Every program in a `PROGRAMS` list named `test_*` is a test: `make test`
  builds and runs them all, and `make test_foo` builds and runs one.
- The test framework is the `testing` module, declared in `<testing.h>`. Its
  public names use the `testing_` prefix (see Code style).
- A driver calls `init_testing(ego, argc, argv)`, registers its tests with
  `testing_add(name, fn)` and named groups with `testing_add_list(name, list)`,
  and returns the result of `testing_go()` from `main()`. A list is a
  comma-separated list of test names without spaces; running a group runs the
  tests it lists.
- Each test runs at most once per run, however many times it is named
  directly or through groups.
- Checks use `TEST(expr)`, which stays enabled in release builds. The first
  failing check prints `file:line: bug: expr` and terminates the driver; the
  `test` task in `.vscode/tasks.json` reports it in VSCodium.
- A driver runs all its tests in the order they were added, or only the tests
  named on the command line. `-v` prints each test as it starts, and `--` ends
  the options. An unknown option or test name is an error. Arguments are
  processed in a single pass on purpose, so an option only applies to the
  tests named after it. A driver that ran no test function fails.
- A test that needs files writes them to `out/<compiler>/test/`, which it
  gets as `TEST_DIR` from the build (`make test` creates the directory), and
  removes them when it succeeds, so a failing test leaves its file for
  inspection. Test data such as small BASIC programs is embedded in the test
  as strings rather than kept in separate files.
- Tests in `ast` build trees by hand with the `build_*()` functions in
  `src/ast/build.test.c`, declared in `test_ast.h`. Nodes are only created
  while a line is built, between `ast_begin_line()` and `ast_end_line()`;
  `build_line()` starts a self-contained one. Tests in modules that can parse
  write BASIC instead.

## Code style

Follow the existing code. In short:

- 4 spaces for indentation in C; tabs in the Makefile.
- Opening brace on its own line for functions, on the same line for control
  statements. Always use braces.
- `snake_case` for functions, variables and types (no `_t` suffix).
- In identifiers and file names, "expression", "statement" and "program" are
  shortened to `expr`, `stmt` and `prog`, as in `ast_stmt`, `parse_prog()`
  and `ast/prog.h`. Comments, documentation and messages use the full words.
  "analysis" is not shortened.
- Function-like macros are meant to look like functions, so they are named
  like functions: `unused(var)`, `elements(arr)`. `UPPER_CASE` is for
  object-like macros and constants (`MAX_TESTS`). `TEST()` is the one
  exception.
- Module prefixes are not mandatory. Use one on a public function, macro, type
  or variable only where a name conflict is likely; otherwise prefer the plain
  name. The testing module uses `testing_` because test drivers name their own
  functions `test_*`.
- File-local functions are `static`.
- All global state of a library is in its one global struct (`runtime`,
  `common`, `ast`, `parser`, `analysis`), declared in its `init.h` together with the
  types of its members, one struct per source file that needs state. No
  mutable `static` variables in a library, neither at file scope nor in
  functions: that keeps the state in view, keeps a library usable where the
  user does not know its insides, and leaves a way open to several instances
  or threads. `static const` tables are fine. So are tables built once by the
  module's `init_*()` and only read afterwards, such as the keyword groups in
  `parser/token.c`, though they are still state that is not in the struct.
  Test code is not a library: a `static` local that must survive `longjmp()`
  is fine there, while library code uses `volatile` for that.
- The `*` belongs to the type: `const char* name`.
- `//` comments. One short comment line above every function, type and group of
  declarations.
- Markers in comments, so they can be found with grep: `TODO:` for something
  to come back to, `PERF:` for a known chance to make the code faster,
  saying what costs and what could be done instead, and `NOTE:` for
  something worth knowing that the code does not show.
- Two blank lines between top-level items.
- Headers use the `.h` extension and include guards of the form `NAME_H`, closed
  with `#endif // NAME_H`.
- Every file includes what it uses itself, and nothing more: the public
  headers first, then standard headers, each group in alphabetical order, and
  last any private header of the module, such as `"test_runtime.h"`. A file
  does not rely on a header to bring in another one. The one exception is
  `"features.h"` in `runtime`: a source that needs a feature test macro,
  such as `_POSIX_C_SOURCE` for `clock_gettime()`, includes it before
  anything else, marked `// IWYU pragma: keep`. Feature test macros are
  never defined anywhere else.
- Inside a library module, sources include the specific headers they need,
  such as `<runtime/chars.h>`, never the gathering header `<runtime.h>`. The
  build defines `<MODULE>_LIBRARY` for the objects of every library, such as
  `RUNTIME_LIBRARY`, and a gathering header such as `<runtime.h>` stops with
  `#error` when it is set. `<common.h>` and `<parser.h>` do the same.
- Code in another module is a user of the library, and includes only its
  gathering header, such as `<runtime.h>` in `common` or `parser`, never its
  specific headers: a user must not depend on how the library is divided.
  This holds for sources, tests and public headers alike. Every header in
  `include/<module>/` stops with `#error` unless `<MODULE>_MODULE` is defined,
  which the build does for all files of the module, or it is included from
  `<module>.h`. `.clangd` defines `<MODULE>_MODULE` the same way for Codium.
- A header in `include/<module>/` starts with its `#error` check, before any
  `#include`, and includes another header of the same module relatively and
  first, such as `#include "token.h"`; a source file uses the full form, such
  as `<parser/token.h>`.
- Programs (files with `main()`) include the gathering header, so its use from
  outside the module is tested. Its includes are marked
  `// IWYU pragma: begin_exports` / `end_exports`, so clangd counts symbols
  reached through it as included.
- Messages to the user (errors, warnings and information) go through the
  `msg_` functions in `common`, never directly to `std_error`. A message is
  built with `msg_begin()`, `msg_print()` and the other `msg_` functions and
  written by `msg_report()`, or written in one call by `msg_info()`,
  `msg_warning()`, `msg_error()` and their `_at` variants. The source line
  is given with `msg_source()` when it is the line just typed, as on the
  command line of `parseln`, so only `^` is written under it, and with
  `msg_prog_line()` when it is a line of a program, which is written in
  full. An error does not
  return: it goes on with `longjmp()` to `*common.on_error` when
  `common.interactive` is set, and otherwise ends the program. How to catch
  errors, nest handlers and avoid leaks is described in
  `include/common/message.h`: in short, save `common.on_error`, point it at a
  local `jmp_buf`, and put it back after the `if`/`else` around `setjmp()`;
  whatever is allocated before an error must be reachable from the handler.
  A module whose state an error can leave half set has a `<module>_recover()`
  that brings it back to rest, such as `ast_recover()`, which stops building
  a line, and `parser_recover()`, which frees the line being parsed and a
  program being loaded, and calls `ast_recover()`. The one who catches the
  error calls the recover functions of the modules it used, so it can be seen
  what happens; there is no registry. Functions that would start on such
  state with `assert()` that it is at rest, which catches a missing recover.
  `runtime`
  cannot use `common` and reports its own run-time errors. Tests that check
  messages capture them with `msg_capture()` and `msg_release()` rather than
  setting `common.msg.out` themselves. An error that ends the program while
  messages are captured is also written to the output used before, so a test
  that reaches `die()` unexpectedly does not fail silently, and a breakpoint
  in `die()` still shows the stack. `panic()` and
  `assert()` are for internal errors only, never for problems in a BASIC
  program.
- Functions without parameters are declared `(void)`.
