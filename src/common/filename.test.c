#include <common/cbuffer.h>
#include <common/filename.h>
#include <common/io.h>
#include <runtime.h>
#include <testing.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include "test_common.h"


// Parse 'text' and test that it gives 'result'
static bool parses_as(const char* text, fspec_result result, file_spec* spec)
{
    return fspec_parse(spec, range_z(text)) == result;
}


// Test that 'text' is a CBM name with the given parts
static bool is_cbm(const char* text, const char* name, bool replace,
                   char type, char mode)
{
    file_spec spec;
    return parses_as(text, fspec_ok, &spec)
        && spec.kind == fspec_cbm
        && equals_rz(spec.name, name)
        && spec.replace == replace
        && spec.type == type
        && spec.mode == mode;
}


// Test that 'text' is a native path, used as written
static bool is_native(const char* text)
{
    file_spec spec;
    return parses_as(text, fspec_ok, &spec)
        && spec.kind == fspec_native
        && equals_rz(spec.name, text);
}


// Test that 'text' gives the problem 'result'
static bool fails(const char* text, fspec_result result)
{
    file_spec spec;
    return parses_as(text, result, &spec);
}


// Test that 'text' is a native path for a file on disk, with the given name
// and suffixes
static bool is_disk_native(const char* text, const char* name, char type, char mode)
{
    file_spec spec;
    return fspec_parse_disk(&spec, range_z(text)) == fspec_ok
        && spec.kind == fspec_native
        && equals_rz(spec.name, name)
        && spec.type == type
        && spec.mode == mode;
}


// For a file on disk, a native path may end in a type, a mode, or both,
// each one letter; anything else after a ',' is part of the name. CBM names
// are as for LOAD
static void test_disk(void)
{
    TEST(is_disk_native("scores.txt", "scores.txt", '\0', '\0'));
    TEST(is_disk_native("image.png,u", "image.png", 'U', '\0'));
    TEST(is_disk_native("out.csv,S,W", "out.csv", 'S', 'W'));
    TEST(is_disk_native("out.csv,s,a", "out.csv", 'S', 'A'));
    TEST(is_disk_native("data,sales.txt", "data,sales.txt", '\0', '\0'));
    TEST(is_disk_native("x,w", "x", '\0', 'W'));
    TEST(is_disk_native("out.txt,a", "out.txt", '\0', 'A'));
    TEST(is_disk_native("a,b,w", "a,b", '\0', 'W'));
    TEST(is_disk_native("x,q", "x,q", '\0', '\0'));
    TEST(is_disk_native("a/,s", "a/", 'S', '\0'));
    TEST(is_native("image.png,u"));
    file_spec spec;
    TEST(fspec_parse_disk(&spec, range_z("@0:SCORES,S,W")) == fspec_ok);
    TEST(spec.kind == fspec_cbm && spec.replace && spec.type == 'S' && spec.mode == 'W');
    TEST(equals_rz(spec.name, "SCORES"));
    TEST(fspec_parse_disk(&spec, range_z("X,W")) == fspec_ok);
    TEST(spec.kind == fspec_cbm && spec.type == '\0' && spec.mode == 'W');
    TEST(fspec_parse_disk(&spec, range_z("X,W,S")) == fspec_bad_suffix);
}


// Telling CBM names and native paths apart
static void test_kinds(void)
{
    TEST(is_cbm("DEL2", "DEL2", false, '\0', '\0'));
    TEST(is_cbm("DEL 2.BAS", "DEL 2.BAS", false, '\0', '\0'));
    TEST(is_cbm("*", "*", false, '\0', '\0'));
    TEST(is_cbm("$", "$", false, '\0', '\0'));
    TEST(is_cbm("123", "123", false, '\0', '\0'));

    TEST(is_native("del2"));
    TEST(is_native("Del2.bas"));
    TEST(is_native("GAMES/DEL2"));
    TEST(is_native("GAMES\\DEL2"));
    TEST(is_native("./README"));
    TEST(is_native("/usr/share/DEL2"));
    TEST(is_native("C:\\GAMES\\DEL2.BAS"));
    TEST(is_native("C:DEL2"));
    TEST(is_native("c:del2"));
    TEST(is_native("my,file.bas"));     // Commas are part of a native path
}


// The CBM prefix: '@', drive digits and ':'
static void test_prefix(void)
{
    TEST(is_cbm("0:DEL2", "DEL2", false, '\0', '\0'));
    TEST(is_cbm("12:DEL2", "DEL2", false, '\0', '\0'));
    TEST(is_cbm(":DEL2", "DEL2", false, '\0', '\0'));
    TEST(is_cbm("@0:DEL2", "DEL2", true, '\0', '\0'));
    TEST(is_cbm("@:DEL2", "DEL2", true, '\0', '\0'));
    TEST(is_cbm("@DEL2", "@DEL2", false, '\0', '\0'));

    // After a prefix, it is a CBM name whatever it holds
    TEST(is_cbm("0:del2", "del2", false, '\0', '\0'));
}


// Type and mode after the name of a CBM name
static void test_suffixes(void)
{
    TEST(is_cbm("DEL2,P", "DEL2", false, 'P', '\0'));
    TEST(is_cbm("DATA,S,W", "DATA", false, 'S', 'W'));
    TEST(is_cbm("DATA,SEQ,WRITE", "DATA", false, 'S', 'W'));
    TEST(is_cbm("DATA,s,w", "DATA", false, 'S', 'W'));
    TEST(is_cbm("0:DATA,U,A", "DATA", false, 'U', 'A'));
    TEST(is_cbm("DATA,L", "DATA", false, 'L', '\0'));
    TEST(is_cbm("DATA,P,M", "DATA", false, 'P', 'M'));
    TEST(is_cbm("@0:DEL2,P,R", "DEL2", true, 'P', 'R'));

    TEST(fails("DEL2,", fspec_bad_suffix));
    TEST(fails("DEL2,X", fspec_bad_suffix));
    TEST(fails("DEL2,P,X", fspec_bad_suffix));
    TEST(fails("DEL2,P,", fspec_bad_suffix));
    TEST(fails("DEL2,P,R,X", fspec_bad_suffix));
    TEST(fails("DEL2,,R", fspec_bad_suffix));
}


// Names that are not allowed
static void test_problems(void)
{
    TEST(fails("", fspec_empty));
    TEST(fails("0:", fspec_empty));
    TEST(fails("@:", fspec_empty));
    TEST(fails(",P", fspec_empty));

    TEST(fails("0:A:B", fspec_colon));
    TEST(fails("AB:C", fspec_colon));
    TEST(fails("ab:c", fspec_colon));
    TEST(fails("C:\\A:B", fspec_colon));
    TEST(fails("del2.bas:stream", fspec_colon));

    file_spec spec;
    TEST(fspec_parse(&spec, range_n("DE\0L2", 5)) == fspec_nul);
    TEST(fspec_parse(&spec, range_n("del2\0", 5)) == fspec_nul);

    // Every problem has a description
    TEST(!equals_zz(fspec_problem(fspec_empty), "(bad)"));
    TEST(!equals_zz(fspec_problem(fspec_colon), "(bad)"));
    TEST(!equals_zz(fspec_problem(fspec_nul), "(bad)"));
    TEST(!equals_zz(fspec_problem(fspec_bad_suffix), "(bad)"));
}


// Directory where the test files are made: that of the test driver, so they
// end up in out/
static char_range test_dir(void)
{
    const char* argv0 = runtime.cmdline.argc ? runtime.cmdline.argv[0] : NULL;
    if (!argv0) {
        return range_n("", 0);
    }
    path_parts parts;
    path_split(&parts, argv0);
    return path_directory(&parts);
}


// Path of 'name' in the test directory
static const char* test_path(char_buffer* buf, const char* name)
{
    cbuf_clear(buf);
    cbuf_putr(buf, test_dir());
    cbuf_putz(buf, name);
    return cbuf_getz(buf);
}


// Make a file 'name' in the test directory
static void make_file(const char* name)
{
    char_buffer buf;
    cbuf_init(&buf, 0);
    FILE* fp = fopen(test_path(&buf, name), "wb");
    TEST(fp != NULL);
    fputc('x', fp);
    fclose(fp);
    cbuf_free(&buf);
}


// Remove a file 'name' from the test directory
static void remove_file(const char* name)
{
    char_buffer buf;
    cbuf_init(&buf, 0);
    remove(test_path(&buf, name));
    cbuf_free(&buf);
}


// Open 'text' with fspec_open() and test that it finds the file 'name' in
// the test directory, or nothing if 'name' is NULL. With 'any_case', the case
// of the name found is not tested
static bool finds(const char* text, const char* name, bool any_case)
{
    file_spec spec;
    TEST(fspec_parse(&spec, range_z(text)) == fspec_ok);
    io_file file;
    bool found = fspec_open(&file, &spec, test_dir());
    if (!found || !name) {
        io_close(&file);
        return !found && !name;
    }
    char_buffer buf;
    cbuf_init(&buf, 0);
    const char* expect = test_path(&buf, name);
    bool same = any_case ? iequals_zz(file.path, expect)
                         : equals_zz(file.path, expect);
    io_close(&file);
    cbuf_free(&buf);
    return same;
}


// Test if the file system ignores case, as on Windows and usually on macOS
static bool case_ignored(void)
{
    make_file("fname_case.tmp");
    file_spec spec;
    fspec_parse(&spec, range_z("FNAME_CASE.TMP"));
    io_file file;
    bool found = fspec_open(&file, &spec, test_dir());
    io_close(&file);
    remove_file("fname_case.tmp");
    return found;
}


// Finding programs
static void test_open(void)
{
    bool any_case = case_ignored();

    // Extensions are tried, and lower case after the name as written
    make_file("fname_a.bas");
    TEST(finds("FNAME_A", "fname_a.bas", any_case));
    TEST(finds("0:FNAME_A,P", "fname_a.bas", any_case));
    TEST(finds("FNAME_A.BAS", "fname_a.bas", any_case));
    TEST(finds("fname_a.bas", "fname_a.bas", false));
    TEST(finds("fname_a", NULL, false));    // No extension for native paths
    TEST(finds("FNAME_A.PRG", NULL, false));
    remove_file("fname_a.bas");

    // No extension is tried last
    make_file("FNAME_B");
    TEST(finds("FNAME_B", "FNAME_B", false));
    remove_file("FNAME_B");

    // The order of the search, where case matters
    if (!any_case) {
        make_file("fname_c.bas");
        make_file("FNAME_C.PRG");
        TEST(finds("FNAME_C", "FNAME_C.PRG", false));
        make_file("FNAME_C");
        TEST(finds("FNAME_C", "FNAME_C.PRG", false));
        make_file("FNAME_C.BAS");
        TEST(finds("FNAME_C", "FNAME_C.BAS", false));
        remove_file("FNAME_C.BAS");
        remove_file("FNAME_C.PRG");
        TEST(finds("FNAME_C", "FNAME_C", false));
        remove_file("FNAME_C");
        TEST(finds("FNAME_C", "fname_c.bas", false));
        remove_file("fname_c.bas");
    }

    TEST(finds("FNAME_NONE", NULL, false));
}


// Tests of filename.c
void test_filename(void)
{
    test_disk();
    test_kinds();
    test_prefix();
    test_suffixes();
    test_problems();
    test_open();
}
