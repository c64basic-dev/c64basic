#include <runtime/chars.h>
#include <runtime/fsys.h>
#include <testing.h>
#include <stdbool.h>
#include <string.h>
#include "test_runtime.h"


static void test_ms(void)
{
    const char* path;
    const char* begin;
    const char* end;

    path = "a:";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + 2);
    TEST(end == begin);

    path = "C:file.ext";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + 2);
    TEST(end == begin + 8);

    path = "\\\\server\\share";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + strlen(path));
    TEST(end == begin);

    path = "\\\\server\\share//file";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + 16);
    TEST(end == begin + 4);

    path = "//server/share/file...";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + 15);
    TEST(end == begin + 4);

    path = "//ser:ver/share/file...";
    begin = ms_filename_begin(path + 5);
    end = ms_filename_end(begin);
    TEST(begin == end);

    path = "file.ext1.ext2";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path);
    TEST(end == begin + strlen(path));

    path = "file.ext1.ext2.";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path);
    TEST(end == begin + strlen(path) - 1);

    path = "C:\\dir\\file.ext";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + 7);
    TEST(end == begin + 8);

    path = "file. .";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path);
    TEST(end == begin + 4);

    path = "file ..";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path);
    TEST(end == begin + 4);

    path = "..";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path);
    TEST(end == begin);

    path = "dir\\a:b";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + strlen(path));
    TEST(end == begin);

    path = "file:stream";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + strlen(path));
    TEST(end == begin);

    path = "a\\\\b";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + 3);
    TEST(end == begin + 1);

    path = "dir/sub\\file";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + 8);
    TEST(end == begin + 4);

    path = "C:\\dir\\";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + strlen(path));
    TEST(end == begin);

    path = "";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path);
    TEST(end == begin);

    // Allowed, though unusual: space, punctuation and non-ASCII (UTF-8 "ae")
    path = "dir\\a b!#~.txt";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + 4);
    TEST(end == begin + 10);

    path = "dir\\\xC3\xA6.txt";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + 4);
    TEST(end == begin + 6);

    // A reserved character anywhere makes the path invalid, so the name is
    // empty
    path = "d<r\\file";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + strlen(path));
    TEST(end == begin);

    static const char reserved[] = "<>:\"|?*";
    for (const char* pos = reserved; *pos; ++pos) {
        char name[] = "dir\\fi?le";
        name[6] = *pos;
        begin = ms_filename_begin(name);
        end = ms_filename_end(begin);
        TEST(begin == name + strlen(name));
        TEST(end == begin);
    }

    // So does a control character
    for (int ch = 1; ch < ' '; ++ch) {
        char name[] = "dir\\fi?le";
        name[6] = (char)ch;
        begin = ms_filename_begin(name);
        end = ms_filename_end(begin);
        TEST(begin == name + strlen(name));
        TEST(end == begin);
    }

    // DOS device paths
    path = "\\\\?\\C:\\dir\\file.ext";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + 11);
    TEST(end == begin + 8);

    path = "\\\\.\\C:\\file";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + 7);
    TEST(end == begin + 4);

    path = "//./C:/file";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + 7);
    TEST(end == begin + 4);

    path = "\\\\?\\Volume{b75e2c83-0000-0000-0000-602f00000000}\\Test\\Foo.txt";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + strlen(path) - 7);
    TEST(end == begin + 7);

    path = "\\\\.\\COM1";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + strlen(path));
    TEST(end == begin);

    path = "\\\\?\\UNC\\server\\share\\dir\\file";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + 25);
    TEST(end == begin + 4);

    path = "\\\\.\\unc\\server\\share";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + strlen(path));
    TEST(end == begin);

    path = "\\\\?\\UNCdir\\file";
    begin = ms_filename_begin(path);
    end = ms_filename_end(begin);
    TEST(begin == path + 11);
    TEST(end == begin + 4);

    char_range name;
    name = ms_program_name("dir\\name.exe");
    TEST(equals_rz(name, "dir\\name"));
    name = ms_program_name("dir\\name.other");
    TEST(equals_rz(name, "dir\\name.other"));
    name = ms_program_name("C:\\dir\\PROG.EXE..");
    TEST(equals_rz(name, "C:\\dir\\PROG"));
    name = ms_program_name("dir.exe\\name");
    TEST(equals_rz(name, "dir.exe\\name"));
}


static void test_posix(void)
{
    const char* path;
    const char* begin;
    const char* end;

    path = "/";
    begin = posix_filename_begin(path);
    end = posix_filename_end(begin);
    TEST(begin == path + 1);
    TEST(end == begin);

    path = "/\\";
    begin = posix_filename_begin(path);
    end = posix_filename_end(begin);
    TEST(begin == path + 1);
    TEST(end == begin + 1);

    path = "/dir1/dir2/file";
    begin = posix_filename_begin(path);
    end = posix_filename_end(begin);
    TEST(begin == path + 11);
    TEST(end == begin + 4);

    path = "dir/file";
    begin = posix_filename_begin(path);
    end = posix_filename_end(begin);
    TEST(begin == path + 4);
    TEST(end == begin + 4);

    path = "dir/";
    begin = posix_filename_begin(path);
    end = posix_filename_end(begin);
    TEST(begin == path + 4);
    TEST(end == begin);

    path = "file. ";
    begin = posix_filename_begin(path);
    end = posix_filename_end(begin);
    TEST(begin == path);
    TEST(end == begin + 6);

    path = "a:b\\c";
    begin = posix_filename_begin(path);
    end = posix_filename_end(begin);
    TEST(begin == path);
    TEST(end == begin + 5);

    path = "";
    begin = posix_filename_begin(path);
    end = posix_filename_end(begin);
    TEST(begin == path);
    TEST(end == begin);

    char_range name;
    name = posix_program_name("dir\\name.exe");
    TEST(equals_rz(name, "dir\\name.exe"));
    name = posix_program_name("dir\\name.other");
    TEST(equals_rz(name, "dir\\name.other"));
    name = posix_program_name("dir/name.exe");
    TEST(equals_rz(name, "dir/name.exe"));
}


// Split 'path' with 'split' and compare the components
static bool split_is(void (*split)(path_parts*, const char*), const char* path,
                     const char* dir, const char* base, const char* ext)
{
    path_parts parts;
    split(&parts, path);
    return equals_rz(path_directory(&parts), dir)
        && equals_rz(path_basename(&parts), base)
        && equals_rz(path_extension(&parts), ext);
}


static void test_split_ms(void)
{
    TEST(split_is(ms_path_split, "C:\\dir\\file.ext", "C:\\dir\\", "file", ".ext"));
    TEST(split_is(ms_path_split, "dir/sub\\file.tar.gz", "dir/sub\\", "file.tar", ".gz"));
    TEST(split_is(ms_path_split, "\\\\server\\share\\file.txt", "\\\\server\\share\\", "file", ".txt"));
    TEST(split_is(ms_path_split, "PROG.EXE..", "", "PROG", ".EXE"));
    TEST(split_is(ms_path_split, "a.b\\c", "a.b\\", "c", ""));
    TEST(split_is(ms_path_split, "dir\\", "dir\\", "", ""));
    TEST(split_is(ms_path_split, ".bashrc", "", ".bashrc", ""));
    TEST(split_is(ms_path_split, ".x.y", "", ".x", ".y"));
    TEST(split_is(ms_path_split, "a.", "", "a", ""));
    TEST(split_is(ms_path_split, "...", "", "", ""));
    TEST(split_is(ms_path_split, "", "", "", ""));
}


static void test_split_posix(void)
{
    TEST(split_is(posix_path_split, "dir/file.ext", "dir/", "file", ".ext"));
    TEST(split_is(posix_path_split, "/a/b.d/file", "/a/b.d/", "file", ""));
    TEST(split_is(posix_path_split, "a.b.c", "", "a.b", ".c"));
    TEST(split_is(posix_path_split, "dir\\file.ext", "", "dir\\file", ".ext"));
    TEST(split_is(posix_path_split, "dir/", "dir/", "", ""));
    TEST(split_is(posix_path_split, "/", "/", "", ""));
    TEST(split_is(posix_path_split, ".bashrc", "", ".bashrc", ""));
    TEST(split_is(posix_path_split, "dir/.x.y", "dir/", ".x", ".y"));
    TEST(split_is(posix_path_split, "a.", "", "a", "."));
    TEST(split_is(posix_path_split, ".", "", ".", ""));
    TEST(split_is(posix_path_split, "..", "", "..", ""));
    TEST(split_is(posix_path_split, "...", "", "...", ""));
    TEST(split_is(posix_path_split, "", "", "", ""));
}


// The host's path_split(), with a path that means the same on all hosts
static void test_split(void)
{
    path_parts parts;
    path_split(&parts, "dir/file.ext");
    TEST(equals_rz(path_directory(&parts), "dir/"));
    TEST(equals_rz(path_filename(&parts), "file.ext"));
    TEST(equals_rz(path_basename(&parts), "file"));
    TEST(equals_rz(path_extension(&parts), ".ext"));
}


void test_fsys(void)
{
    test_ms();
    test_posix();
    test_split_ms();
    test_split_posix();
    test_split();
}
