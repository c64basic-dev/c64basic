# -----------------------------------------------------------------------------
#	Settings
# -----------------------------------------------------------------------------

.DEFAULT_GOAL := all

MAKEFLAGS += --no-print-directory

# No built-in rules or variables, so make can never fall back on eg. 'cc'.
# Every rule it may use is written below
MAKEFLAGS += --no-builtin-rules --no-builtin-variables
.SUFFIXES:

IF_DEBUG   := defined
IF_WINDOWS := $(filter $(OS),Windows_NT)

COMPILER ?= $(if $(IF_WINDOWS),msc,clang)
OUT      := out/$(COMPILER)
ZIP  	 := c64basic.zip
ZIP.OLD  := $(wildcard $(ZIP))
ZIPPED   := README COPYING doc src include bas .vscode CLAUDE.md Makefile compile_flags.txt
CLEAN    := $(wildcard out)

 
# -----------------------------------------------------------------------------
#	Compilers
# -----------------------------------------------------------------------------

#               family  driver   std    extra compile flags
TOOL.clang   := gnu     clang    c99    -pedantic
TOOL.clang++ := gnu     clang++  c++11  -pedantic -x c++
TOOL.gcc     := gnu     gcc      c99    -pedantic
TOOL.gcc++   := gnu     g++      c++11  -pedantic
TOOL.tcc     := gnu     tcc      c99
TOOL.msc     := msc     cl       c17
TOOL.msc++   := msc     cl       c++17  -TP

TOOL := $(TOOL.$(COMPILER))
ifndef TOOL
$(error Unsupported: COMPILER=$(COMPILER))
endif

FAMILY    := $(word 1,$(TOOL))
CC.DRIVER := $(word 2,$(TOOL))
STD       := $(word 3,$(TOOL))
CC.EXTRA  := $(wordlist 4,99,$(TOOL))

ifeq ($(FAMILY),gnu)
	O := .o
	P := lib
	A := .a
	X := $(if $(IF_WINDOWS),.exe)
	CC.FLAGS   := $(if $(IF_DEBUG),-g -DDEBUG,-O2) -std=$(STD) -Wall -Wextra -Iinclude
	CC.COMPILE  = $(CC.DRIVER) $(CC.FLAGS) $(CC.EXTRA) $(MODULE.FLAGS) -c -o $@ $<
	CC.LINK     = $(CC.DRIVER) $(CC.FLAGS) -o $@ $^
	AR.DRIVER  := ar
	CC.ARCHIVE  = $(AR.DRIVER) cr $@ $^
	CC.STRICT  := -Werror -Wno-unused-function -Wno-unused-variable -Wno-unused-const-variable
endif

ifeq ($(FAMILY),msc)
	O := .obj
	P :=
	A := .lib
	X := .exe
	CC.FLAGS   := -nologo $(if $(IF_DEBUG),-Zi -DDEBUG -RTC1,-Ox -GL) -std:$(STD) -Iinclude -permissive- -W4 -D_CRT_SECURE_NO_WARNINGS
	CC.COMPILE  = $(CC.DRIVER) $(CC.FLAGS) $(CC.EXTRA) $(MODULE.FLAGS) $(XWIN.CFLAGS) -c -Fo$@ $<
	CC.LINK     = $(CC.DRIVER) $(CC.FLAGS) $(XWIN.LFLAGS) -Fe$@ $^ -link -incremental:no $(XWIN.LIBS)
	AR.DRIVER  := lib
	CC.ARCHIVE  = $(AR.DRIVER) -nologo -out:$@ $^
	CC.STRICT  := -WX -wd4505
endif

# The C compilers, as opposed to C++
IF_C := $(filter-out c++%,$(STD))

# Tools that run during the build come from HOST, a compiler whose programs
# can run here
HOST   := $(COMPILER)
HOST.X := $X

# Outside Windows the msc family cross-compiles with clang-cl against the
# Microsoft CRT and Windows SDK fetched by xwin
ifeq ($(FAMILY)$(IF_WINDOWS),msc)
	HOST        := clang
	HOST.X      :=
	XWIN        := $(HOME)/xwin
	CC.DRIVER   := clang-cl
	AR.DRIVER   := llvm-lib
	XWIN.CFLAGS := $(foreach d,crt/include sdk/include/ucrt sdk/include/um sdk/include/shared,-imsvc $(XWIN)/$d)
	XWIN.LFLAGS := -fuse-ld=lld -Wno-unused-command-line-argument
	XWIN.LIBS   := $(foreach d,crt/lib sdk/lib/um sdk/lib/ucrt,-libpath:$(XWIN)/$d/x86_64) -ignore:4099
	CC.STRICT   += -Wno-unused-function -Wno-unused-variable -Wno-unused-const-variable
endif


# -----------------------------------------------------------------------------
#	Modules
# -----------------------------------------------------------------------------

# Every module is a directory src/<module>/. A library module is archived into
# a library from all its sources, except its tests (*.test.c) and programs.
# USES lists the modules a module uses directly, nearest first; what they use
# in turn follows from their own USES. TEST_USES lists modules that only the
# test driver of a module uses, besides those in USES, and PROGRAM_USES those
# that only its other programs use. PROGRAMS lists the
# sources in the module that have a main(). A program named test_<module> is
# the test driver of the module: it is also linked with the tests, the
# libraries of TEST_USES and the testing library.

LIBRARIES := testing runtime common ast parser analysis compiler
MODULES   := $(LIBRARIES) standalone tools

USES.testing     :=
USES.runtime     :=
USES.common      := runtime
USES.ast         := common runtime
USES.parser      := ast common runtime
USES.analysis    := ast common runtime
USES.compiler    := analysis ast common runtime
USES.standalone  :=
USES.tools       := parser ast common runtime

TEST_USES.analysis := parser
PROGRAM_USES.analysis := parser
TEST_USES.compiler := parser
PROGRAM_USES.compiler := parser

PROGRAMS.testing :=
PROGRAMS.runtime := test_runtime test_rtlink test_rtstatic
PROGRAMS.common  := test_common
PROGRAMS.ast     := test_ast
PROGRAMS.parser  := test_parser parseln parseprg
PROGRAMS.analysis := test_analysis analyzeprg flow
PROGRAMS.compiler := test_compiler c64basicc
PROGRAMS.standalone := $(notdir $(basename $(wildcard src/standalone/*.c)))
PROGRAMS.tools   := $(notdir $(basename $(wildcard src/tools/*.c)))

# Programs with rules of their own, further down
SPECIAL := test_rtlink test_rtstatic


# -----------------------------------------------------------------------------
#	Functions on modules
# -----------------------------------------------------------------------------

upper = $(subst a,A,$(subst b,B,$(subst c,C,$(subst d,D,$(subst e,E,$(subst \
        f,F,$(subst g,G,$(subst h,H,$(subst i,I,$(subst j,J,$(subst k,K,$(subst \
        l,L,$(subst m,M,$(subst n,N,$(subst o,O,$(subst p,P,$(subst q,Q,$(subst \
        r,R,$(subst s,S,$(subst t,T,$(subst u,U,$(subst v,V,$(subst w,W,$(subst \
        x,X,$(subst y,Y,$(subst z,Z,$1))))))))))))))))))))))))))

# Words of $1 with repeats removed, keeping the last of each, as link order
# needs a library after every library that uses it
uniq = $(if $1,$(if $(filter $(firstword $1),$(wordlist 2,$(words $1),$1)),,$(firstword \
       $1)) $(call uniq,$(wordlist 2,$(words $1),$1)))

# Modules used by module $1, directly or not, in link order
uses = $(call uniq,$(foreach m,$(USES.$1),$m $(call uses,$m)))

# Files of module $1
sources   = $(wildcard src/$1/*.c)
tests.c   = $(filter %.test.c,$(call sources,$1))
library.c = $(filter-out $(call tests.c,$1) $(PROGRAMS.$1:%=src/$1/%.c),$(call sources,$1))
public.h  = $(wildcard include/$1.h include/$1/*.h)
private.h = $(wildcard src/$1/*.h) $(HEADERS.$1)

# Build outputs of module $1
objects   = $(patsubst src/%.c,$(OUT)/%$O,$1)
library.o = $(call objects,$(call library.c,$1)) $(OBJECTS.$1)
tests.o   = $(call objects,$(call tests.c,$1))
library.a = $(if $(filter $1,$(LIBRARIES)),$(OUT)/lib/$P$1$A)
programs  = $(PROGRAMS.$1:%=$(OUT)/bin/%$X)

# Modules that the test driver of module $1 uses, directly or not, in link
# order: those of USES and TEST_USES
test.uses = $(call uniq,$(call uses,$1) $(foreach m,$(TEST_USES.$1),$m $(call uses,$m)))

# Modules that the other programs of module $1 use, directly or not, in link
# order: those of USES and PROGRAM_USES
program.uses = $(call uniq,$(call uses,$1) $(foreach m,$(PROGRAM_USES.$1),$m $(call uses,$m)))

# Libraries that a program in module $1 is linked with, in link order, and
# those that its test driver is linked with
libraries      = $(foreach m,$1 $(call program.uses,$1),$(call library.a,$m))
test.libraries = $(foreach m,$1 $(call test.uses,$1),$(call library.a,$m))

# Module of object file $1, and of program name $1
module.of.object  = $(firstword $(subst /, ,$(patsubst $(OUT)/%,%,$1)))
module.of.program = $(firstword $(foreach m,$(MODULES),$(if $(filter $1,$(PROGRAMS.$m)),$m)))

# Headers that an object in module $1 with stem $2 depends on: all headers of
# its module, the public headers of the modules it uses, for the tests and
# the test driver those of the modules in TEST_USES and the testing library,
# and for the other programs those of the modules in PROGRAM_USES
is.test        = $(filter %.test test_$1,$(notdir $2))
is.program     = $(filter $(PROGRAMS.$1),$(notdir $2))
object.uses    = $(if $(call is.test,$1,$2),$(call test.uses,$1),$(if \
                 $(call is.program,$1,$2),$(call program.uses,$1),$(call uses,$1)))
object.headers = $(call public.h,$1) $(call private.h,$1) \
                 $(foreach m,$(call object.uses,$1,$2),$(call public.h,$m)) \
                 $(if $(call is.test,$1,$2),$(call public.h,testing))

# Prerequisites of program $1 in module $2
program.inputs = $(OUT)/$2/$1$O \
                 $(if $(filter test_$2,$1),$(call tests.o,$2) $(call test.libraries,$2),$(call libraries,$2)) \
                 $(if $(filter test_$2,$1),$(call library.a,testing))

# Extra compile flags for the object being built: the module's own flags,
# <MODULE>_MODULE, which lets the module's own sources include its specific
# headers in include/<module>/ (elsewhere they stop with #error unless
# included from <module>.h), and <MODULE>_LIBRARY when it goes into a
# library, which stops the gathering header <module>.h with #error
MODULE.NAME  = $(call module.of.object,$@)
MODULE.FLAGS = $(CFLAGS.$(MODULE.NAME)) -D$(call upper,$(MODULE.NAME))_MODULE \
               $(if $(filter $@,$(call library.o,$(MODULE.NAME))),$(if \
               $(call library.a,$(MODULE.NAME)),-D$(call upper,$(MODULE.NAME))_LIBRARY))


# -----------------------------------------------------------------------------
#	Build rules
# -----------------------------------------------------------------------------

MKDIR = mkdir -p $(@D)

define COMPILE
	$(MKDIR)
	$(CC.COMPILE)
endef

# The library is made anew, as ar would keep members whose sources are gone
define ARCHIVE
	$(MKDIR)
	rm -f $@
	$(CC.ARCHIVE)
endef

define LINK
	$(MKDIR)
	$(CC.LINK)
endef

ALL.O := $(foreach m,$(MODULES),$(call objects,$(call sources,$m)))
ALL.A := $(foreach m,$(LIBRARIES),$(call library.a,$m))
ALL.X := $(foreach m,$(MODULES),$(call programs,$m))

# Second expansion lets prerequisites depend on the target: $$* is the stem
.SECONDEXPANSION:

$(ALL.O): $(OUT)/%$O: src/%.c $$(call object.headers,$$(call module.of.object,$$@),$$*)
	$(COMPILE)

$(ALL.A): $(OUT)/lib/$P%$A: $$(call library.o,$$*)
	$(ARCHIVE)

$(filter-out $(SPECIAL:%=$(OUT)/bin/%$X),$(ALL.X)): $(OUT)/bin/%$X: $$(call program.inputs,$$*,$$(call module.of.program,$$*))
	$(LINK)

$(MODULES): %: $$(call library.a,$$*) $$(call programs,$$*)

.PHONY: $(MODULES)

# Keep object files
.SECONDARY:

# Remove a target whose recipe failed, so a half-written file is never taken
# as up to date
.DELETE_ON_ERROR:


# -----------------------------------------------------------------------------
#	STANDALONE
# -----------------------------------------------------------------------------

# Small tools that depend on no other module, one program per source. Those
# that run during the build are taken from HOST, always its debug build in
# out/<HOST>. When this build is another, as when cross-compiling or with an
# OUT of its own such as the release build of 'make distrib', they are built
# by a make of their own; that rule always runs, and leaves it to that make to
# decide what is out of date
STANDALONE.HOST := $(PROGRAMS.standalone:%=out/$(HOST)/bin/%$(HOST.X))
BIN2C           := out/$(HOST)/bin/bin2c$(HOST.X)
CHARGEN         := out/$(HOST)/bin/chargen$(HOST.X)
AMALGAMATE      := out/$(HOST)/bin/amalgamate$(HOST.X)
HOST.MAKE       := COMPILER=$(HOST) OUT=out/$(HOST) IF_DEBUG=defined

ifneq (out/$(HOST),$(OUT))
$(STANDALONE.HOST): FORCE
	@$(MAKE) -q $(HOST.MAKE) $@ || $(MAKE) --no-print-directory $(HOST.MAKE) $@

.PHONY: FORCE
endif


# -----------------------------------------------------------------------------
#	RUNTIME
# -----------------------------------------------------------------------------

# The ROM of the character set, compiled into the library from a source
# generated by bin2c, after chargen has built it from its readable form.
# BASIC and the KERNAL are all BRK, made by the runtime (doc/environment.txt)
RUNTIME.GEN   := $(OUT)/src/runtime
RUNTIME.CHARS := $(RUNTIME.GEN)/chargen.rom
RUNTIME.GEN.C := $(RUNTIME.GEN)/roms.c
RUNTIME.GEN.H := $(RUNTIME.GEN)/roms.h
OBJECTS.runtime := $(OUT)/runtime/roms$O
HEADERS.runtime := $(RUNTIME.GEN.H)
CFLAGS.runtime  := -I$(RUNTIME.GEN)

$(RUNTIME.CHARS): src/runtime/chargen.txt $(CHARGEN)
	$(MKDIR)
	$(CHARGEN) $< $@

$(RUNTIME.GEN.C): $(RUNTIME.CHARS) $(BIN2C)
	$(MKDIR)
	$(BIN2C) -C $@ -H $(RUNTIME.GEN.H) -e RT_EXTERN -d RT_STATIC \
		'chargen_rom[4K]=$(RUNTIME.CHARS)'

# bin2c writes the header together with the source
$(RUNTIME.GEN.H): $(RUNTIME.GEN.C) ;

$(OUT)/runtime/roms$O: $(RUNTIME.GEN.C) $(RUNTIME.GEN.H)
	$(COMPILE)

# Links the runtime objects themselves, not the library, so every one of them
# has to resolve without any other module
$(OUT)/bin/test_rtlink$X: $(OUT)/runtime/test_rtlink$O $(call library.o,runtime)
	$(LINK)

# The whole runtime as one C file, everything static, as the compiler is to
# embed it in the programs it generates. features.h comes first, as it must
# come before any system header
RUNTIME.ONE   := $(RUNTIME.GEN)/runtime.c
RUNTIME.ONE.C := src/runtime/features.h $(call library.c,runtime) $(RUNTIME.GEN.C)

$(RUNTIME.ONE): $(RUNTIME.ONE.C) $(call public.h,runtime) $(call private.h,runtime) $(AMALGAMATE)
	$(MKDIR)
	$(AMALGAMATE) -o $@ -l -m -I include -I $(RUNTIME.GEN) -D RUNTIME_MODULE=1 \
		-D RT_EXTERN=static -D RT_STATIC=static $(RUNTIME.ONE.C)

# The file is compiled twice, with warnings as errors, and both copies are
# linked into one program, which fails if the file defines any external
# name. The file is C only, so C++ compilers just build an empty test
RUNTIME.ONE.O := $(if $(IF_C),$(OUT)/runtime/runtime_1$O $(OUT)/runtime/runtime_2$O)

$(RUNTIME.ONE.O): private CC.EXTRA += $(CC.STRICT)
$(RUNTIME.ONE.O): $(RUNTIME.ONE)
	$(COMPILE)

$(OUT)/bin/test_rtstatic$X: $(OUT)/runtime/test_rtstatic$O $(RUNTIME.ONE.O)
	$(LINK)


# -----------------------------------------------------------------------------
#	COMPILER
# -----------------------------------------------------------------------------

# The prelude of every program the compiler generates: the runtime and the
# run-time support for compiled programs (src/compiler/support/), joined by
# amalgamate as for RUNTIME.ONE, and embedded in the compiler by bin2c. The
# sources generated by bin2c come last, as they define its macros, which
# amalgamate -m does not allow later files to use
COMPILER.GEN       := $(OUT)/src/compiler
COMPILER.SUPPORT   := $(wildcard src/compiler/support/*.c)
COMPILER.PRELUDE   := $(COMPILER.GEN)/prelude.txt
COMPILER.PRELUDE.C := $(COMPILER.GEN)/prelude.c
COMPILER.PRELUDE.H := $(COMPILER.GEN)/prelude.h
OBJECTS.compiler   := $(OUT)/compiler/prelude_image$O
HEADERS.compiler   := $(COMPILER.PRELUDE.H)
CFLAGS.compiler    := -I$(COMPILER.GEN)

$(COMPILER.PRELUDE): $(RUNTIME.ONE.C) $(COMPILER.SUPPORT) $(call public.h,runtime) $(call private.h,runtime) $(AMALGAMATE)
	$(MKDIR)
	$(AMALGAMATE) -o $@ -l -m -I include -I $(RUNTIME.GEN) -D RUNTIME_MODULE=1 \
		-D RT_EXTERN=static -D RT_STATIC=static \
		$(filter-out $(RUNTIME.GEN.C),$(RUNTIME.ONE.C)) $(COMPILER.SUPPORT) $(RUNTIME.GEN.C)

$(COMPILER.PRELUDE.C): $(COMPILER.PRELUDE) $(BIN2C)
	$(MKDIR)
	$(BIN2C) -C $@ -H $(COMPILER.PRELUDE.H) 'prelude=$(COMPILER.PRELUDE)'

# bin2c writes the header together with the source
$(COMPILER.PRELUDE.H): $(COMPILER.PRELUDE.C) ;

$(OUT)/compiler/prelude_image$O: $(COMPILER.PRELUDE.C) $(COMPILER.PRELUDE.H)
	$(COMPILE)

# Every test in bas/tests/, a program with an expected output (.out), is
# compiled
# by c64basicc and then by the C compiler with warnings as errors, run, and
# its output compared. A program that is to stop with an error also has a
# file of what it writes to stderr (.err): it must then fail, and that is
# compared too. A program that reads from the keyboard has a file with the
# lines typed (.in), which becomes its standard input; any other program
# gets an empty one. Each program runs in an empty directory of its own,
# which is its disk 8, so files it writes stay there; a directory of files
# beside it (.disk) is copied there first. A file of options for c64basicc
# (.opts) gives them, such as --disk, with paths from the top of the
# project; a directory (.embed) or an image (.d64) to embed with --disk is
# checked for changes. A file of arguments (.args) gives the program its
# command line, where {TOP} is the top of the project, as the program runs
# in a directory of its own. Programs it loads, NAME-*.bas or an example of
# bas/examples, and the texts of bas/texts, are checked for changes too.
# The generated program is C only, so C++ compilers leave this out
BASTEST.DIR     := $(OUT)/test/bas
BASTEST.NAMES   := $(notdir $(basename $(wildcard bas/tests/*.out)))
BASTEST.OK      := $(if $(IF_C),$(BASTEST.NAMES:%=$(BASTEST.DIR)/%.ok))
LIBM            := $(if $(filter gnu,$(FAMILY)),-lm)

$(BASTEST.DIR)/%.c: bas/tests/%.bas $(OUT)/bin/c64basicc$X $$(BASTEST.DEPS)
	$(MKDIR)
	$(OUT)/bin/c64basicc$X $(BASTEST.OPTS) -S -o $@ $<

$(BASTEST.DIR)/%$X: private CC.FLAGS += $(CC.STRICT)
$(BASTEST.DIR)/%$X: $(BASTEST.DIR)/%.c
	$(LINK) $(LIBM)

BASTEST.ERR    = $(wildcard bas/tests/$*.err)
BASTEST.IN     = $(or $(wildcard bas/tests/$*.in),/dev/null)
BASTEST.DISK   = $(wildcard bas/tests/$*.disk)
BASTEST.OPTS   = $(if $(wildcard bas/tests/$*.opts),$(strip $(file <bas/tests/$*.opts)))
BASTEST.DEPS   = $(wildcard bas/tests/$*.opts bas/tests/$*.embed/* bas/tests/$*.d64 \
                            bas/tests/$*.roms/* bas/tests/$*-*.bas bas/examples/*.bas)
BASTEST.TEXTS  = $(wildcard bas/texts/*.txt)
BASTEST.ARGS   = $(if $(wildcard bas/tests/$*.args),$(subst {TOP},$(CURDIR),$(strip $(file <bas/tests/$*.args))))
BASTEST.RUN    = (cd $(BASTEST.DIR)/$*.run && ../$*$X $(BASTEST.ARGS)) < $(BASTEST.IN)

$(BASTEST.DIR)/%.ok: $(BASTEST.DIR)/%$X bas/tests/%.out $$(BASTEST.ERR) $$(wildcard bas/tests/$$*.in bas/tests/$$*.args) $(BASTEST.TEXTS)
	rm -rf $(BASTEST.DIR)/$*.run
	mkdir $(BASTEST.DIR)/$*.run
	$(if $(BASTEST.DISK),cp -R $(BASTEST.DISK)/. $(BASTEST.DIR)/$*.run/)
	$(if $(BASTEST.ERR),! $(BASTEST.RUN) > $(BASTEST.DIR)/$*.got 2> $(BASTEST.DIR)/$*.errgot,$(BASTEST.RUN) > $(BASTEST.DIR)/$*.got)
	cmp $(BASTEST.DIR)/$*.got bas/tests/$*.out
	$(if $(BASTEST.ERR),cmp $(BASTEST.DIR)/$*.errgot $(BASTEST.ERR))
	touch $@

# A program with a file of what the terminal is to show (.screen) runs in a
# pseudo-terminal of 25 by 40 under ptyrun, which types the keys of its
# .keys file, if there is one, and writes what the terminal shows, with the
# colours if the .screen file has them; that is compared. There are no
# pseudo-terminals on Windows, so these are left out there, as they are for
# C++ compilers
SCREEN.NAMES := $(notdir $(basename $(wildcard bas/tests/*.screen)))
SCREEN.OK    := $(if $(IF_C),$(if $(IF_WINDOWS),,$(SCREEN.NAMES:%=$(BASTEST.DIR)/%.screen-ok)))
SCREEN.KEYS   = $(wildcard bas/tests/$*.keys)
SCREEN.RUN    = cd $(BASTEST.DIR)/$*.run && $(CURDIR)/$(OUT)/bin/ptyrun$X \
                $$(grep -q '^=== .*colours$$' $(CURDIR)/bas/tests/$*.screen && echo -c) \
                $(if $(SCREEN.KEYS),-k $(CURDIR)/$(SCREEN.KEYS)) ../$*$X

$(BASTEST.DIR)/%.screen-ok: $(BASTEST.DIR)/%$X bas/tests/%.screen $$(SCREEN.KEYS) $(OUT)/bin/ptyrun$X
	rm -rf $(BASTEST.DIR)/$*.run
	mkdir $(BASTEST.DIR)/$*.run
	($(SCREEN.RUN)) > $(BASTEST.DIR)/$*.screen-got
	cmp $(BASTEST.DIR)/$*.screen-got bas/tests/$*.screen
	touch $@

# Every program is also compiled with -O0, which leaves out all that the
# analysis would let the compiler leave out, and must give exactly the same
# output and errors: so the tests check the optimizing too. The program
# with -O0 is NAME.O0, and runs in NAME.O0.run
BASTEST.O0      := $(BASTEST.OK:%.ok=%.O0.ok)
BASTEST.RUN.O0   = (cd $(BASTEST.DIR)/$*.O0.run && ../$*.O0$X $(BASTEST.ARGS)) < $(BASTEST.IN)

$(BASTEST.DIR)/%.O0.c: bas/tests/%.bas $(OUT)/bin/c64basicc$X $$(BASTEST.DEPS)
	$(MKDIR)
	$(OUT)/bin/c64basicc$X $(BASTEST.OPTS) -O0 -S -o $@ $<

$(BASTEST.DIR)/%.O0.ok: $(BASTEST.DIR)/%.O0$X bas/tests/%.out $$(BASTEST.ERR) $$(wildcard bas/tests/$$*.in bas/tests/$$*.args) $(BASTEST.TEXTS)
	rm -rf $(BASTEST.DIR)/$*.O0.run
	mkdir $(BASTEST.DIR)/$*.O0.run
	$(if $(BASTEST.DISK),cp -R $(BASTEST.DISK)/. $(BASTEST.DIR)/$*.O0.run/)
	$(if $(BASTEST.ERR),! $(BASTEST.RUN.O0) > $(BASTEST.DIR)/$*.O0.got 2> $(BASTEST.DIR)/$*.O0.errgot,$(BASTEST.RUN.O0) > $(BASTEST.DIR)/$*.O0.got)
	cmp $(BASTEST.DIR)/$*.O0.got bas/tests/$*.out
	$(if $(BASTEST.ERR),cmp $(BASTEST.DIR)/$*.O0.errgot $(BASTEST.ERR))
	touch $@

bastests: $(BASTEST.OK) $(BASTEST.O0) $(SCREEN.OK)

# Every test in bas/renum/, a program with what c64renum is to write (.out),
# is renumbered with the arguments of its .args file, if any, and the
# output compared. A program that it is not to renumber also has what it is
# to write to stderr (.err): it must then fail, and that is compared too
RENUMTEST.DIR   := $(OUT)/test/renum
RENUMTEST.NAMES := $(notdir $(basename $(wildcard bas/renum/*.out)))
RENUMTEST.OK    := $(RENUMTEST.NAMES:%=$(RENUMTEST.DIR)/%.ok)
RENUMTEST.ERR    = $(wildcard bas/renum/$*.err)
RENUMTEST.ARGS   = $(if $(wildcard bas/renum/$*.args),$(strip $(file <bas/renum/$*.args)))
RENUMTEST.RUN    = $(OUT)/bin/c64renum$X bas/renum/$*.bas $(RENUMTEST.ARGS)

$(RENUMTEST.DIR)/%.ok: bas/renum/%.bas bas/renum/%.out $(OUT)/bin/c64renum$X \
                       $$(RENUMTEST.ERR) $$(wildcard bas/renum/$$*.args)
	$(MKDIR)
	$(if $(RENUMTEST.ERR),! $(RENUMTEST.RUN) > $(RENUMTEST.DIR)/$*.got 2> $(RENUMTEST.DIR)/$*.errgot,$(RENUMTEST.RUN) > $(RENUMTEST.DIR)/$*.got)
	cmp $(RENUMTEST.DIR)/$*.got bas/renum/$*.out
	$(if $(RENUMTEST.ERR),cmp $(RENUMTEST.DIR)/$*.errgot $(RENUMTEST.ERR))
	touch $@

renumtests: $(RENUMTEST.OK)


# -----------------------------------------------------------------------------
#	Testing
# -----------------------------------------------------------------------------

TESTS := $(filter test_%,$(foreach m,$(MODULES),$(PROGRAMS.$m)))

# Tests write their files in $(OUT)/test/, which they get as TEST_DIR
TEST.DIR   := $(OUT)/test
TEST.FLAGS := -DTEST_DIR=\"$(TEST.DIR)/\"
CFLAGS.common = $(TEST.FLAGS)
CFLAGS.parser = $(TEST.FLAGS)

$(TESTS): %: $(OUT)/bin/%$X
	@mkdir -p $(TEST.DIR)
	$<

# Compilers whose programs can run here are tested; the rest are only built
MATRIX.TEST  := $(if $(IF_WINDOWS),msc msc++,clang clang++ gcc gcc++ tcc)
MATRIX.BUILD := $(if $(IF_WINDOWS),,msc msc++)


# -----------------------------------------------------------------------------
#	The manual
# -----------------------------------------------------------------------------

# HTML pages made by txt2html from the text files in doc/, which are the
# chapters in this order, with a page of contents, out/manual/index.html.
# Made by HOST, as it does not depend on the compiler
MANUAL.FILES := $(addprefix doc/,project.txt limits.txt environment.txt unsupported.txt \
                  optimizing.txt arguments.txt system.txt pipes.txt screen.txt \
                  keyboard.txt devices.txt disk.txt filenames.txt petscii.txt \
                  memory.txt tools.txt compiling.txt development.txt collaboration.txt \
                  license.txt)
MANUAL.DIR   := out/manual
TXT2HTML     := out/$(HOST)/bin/txt2html$(HOST.X)

manual: $(MANUAL.DIR)/index.html

$(MANUAL.DIR)/index.html: $(MANUAL.FILES) $(TXT2HTML)
	$(MKDIR)
	$(TXT2HTML) -o $(MANUAL.DIR) -t "C64 BASIC" $(MANUAL.FILES)


# -----------------------------------------------------------------------------
#	The distribution
# -----------------------------------------------------------------------------

# A binary distribution, made by 'make distrib' (doc/compiling.txt): the
# programs for users as a release build, the manual and BASIC programs to try,
# in out/distrib/<name>/, packed as .tar.gz, or as .zip for Windows. The
# system is that of the programs, so cross-compiling for Windows gives a
# .zip. Deferred, so 'uname' only runs for 'make distrib'. Beside it the
# sources of the last commit, as .tar.gz and as .zip, by git archive; what is
# not to be in them is marked export-ignore in .gitattributes
VERSION          := 1.0
DISTRIB.SYSTEM    = $(if $X,windows,$(shell uname -s | tr A-Z a-z))-$(shell uname -m)
DISTRIB.NAME      = c64basic-$(VERSION)-$(DISTRIB.SYSTEM)
DISTRIB.DIR       = out/distrib/$(DISTRIB.NAME)
DISTRIB.SRC      := c64basic-$(VERSION)-src
DISTRIB.OUT      := out/release/$(COMPILER)
DISTRIB.PROGRAMS := $(addprefix $(DISTRIB.OUT)/bin/,$(addsuffix $X,c64basicc c64renum))
DISTRIB.BAS      := bas/examples bas/texts bas/ahl bas/rugg-feldman
DISTRIB.BENCH    := $(wildcard bas/bench/*.bas)

# Needs a POSIX shell, cp, git, tar and, for Windows, zip (doc/development.txt)
distrib:
	$(MAKE) IF_DEBUG= OUT=$(DISTRIB.OUT) $(DISTRIB.PROGRAMS)
	$(MAKE) manual
	rm -rf $(DISTRIB.DIR) $(DISTRIB.DIR).tar.gz $(DISTRIB.DIR).zip
	mkdir -p $(DISTRIB.DIR)/bin $(DISTRIB.DIR)/doc $(DISTRIB.DIR)/bas/bench
	cp $(DISTRIB.PROGRAMS) $(DISTRIB.DIR)/bin
	cp $(MANUAL.DIR)/*.html $(DISTRIB.DIR)/doc
	cp -R $(DISTRIB.BAS) $(DISTRIB.DIR)/bas
	cp $(DISTRIB.BENCH) $(DISTRIB.DIR)/bas/bench
	cp doc/distrib.txt $(DISTRIB.DIR)/README.txt
	cp COPYING $(DISTRIB.DIR)/COPYING.txt
	cd out/distrib && $(if $X,zip -q -r $(DISTRIB.NAME).zip,tar -czf $(DISTRIB.NAME).tar.gz) $(DISTRIB.NAME)
	git archive --prefix=$(DISTRIB.SRC)/ -o out/distrib/$(DISTRIB.SRC).tar.gz HEAD
	git archive --prefix=$(DISTRIB.SRC)/ -o out/distrib/$(DISTRIB.SRC).zip HEAD


# -----------------------------------------------------------------------------
#	Primary targets
# -----------------------------------------------------------------------------

.PHONY: all again clean C++ test bastests renumtests matrix manual zip distrib nothing $(TESTS)

all: $(MODULES) manual

again: clean all

clean: $(wildcard $(CLEAN))
	$(if $^,rm -rf $^)

C++:
	$(if $(filter $(COMPILER),clang gcc msc),$(MAKE) COMPILER=$(COMPILER)++,)

test: $(TESTS) bastests renumtests

# Needs a POSIX shell (doc/development.txt)
matrix:
	@for c in $(MATRIX.TEST);  do $(MAKE) test COMPILER=$$c || exit 1; done
	@for c in $(MATRIX.BUILD); do $(MAKE) all  COMPILER=$$c || exit 1; done

zip:
	$(if ${ZIP.OLD},rm $(ZIP.OLD))
	zip -q -r -o $(ZIP) $(sort $(ZIPPED))

nothing:
