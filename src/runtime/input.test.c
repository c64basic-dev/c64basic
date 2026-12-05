#include <runtime/bstring.h>
#include <runtime/chars.h>
#include <runtime/init.h>
#include <runtime/input.h>
#include <runtime/istream.h>
#include <testing.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "test_runtime.h"


// The stream the tests read
static istream test_in;


// A file holding 'text', which 'test_in' now reads
static FILE* file_of(const char* text)
{
    FILE* file = tmpfile();
    TEST(file != NULL);
    fputs(text, file);
    rewind(file);
    istream_file(&test_in, file);
    return file;
}


// Whether the next field is the string 'expect'
static bool string_is(const char* expect)
{
    bstring value = NULL;
    if (input_string(&value) != input_ok) {
        return false;
    }
    bool same = equals_rz(bstr_getr(value), expect);
    bstr_release(value);
    return same;
}


// Whether the next field is the number 'expect'
static bool number_is(floating expect)
{
    floating value = -1;
    return input_number(&value) == input_ok && value == expect;
}


// Whether the line goes on after the last field, with 'expect'
static bool extra_is(const char* expect)
{
    char_range rest;
    bool extra = input_extra(&rest);
    return extra && equals_rz(rest, expect);
}


// Whether the field cannot be read, for 'problem', told by 'bad'
static bool redo_is(input_result result, input_problem problem, const char* bad)
{
    return result == input_redo && runtime.input.problem == problem
           && (!bad || equals_rz(runtime.input.bad, bad));
}


// Lines end at a newline, with or without a CR, or at the end of the input,
// and lose the spaces at the end. An empty line holds one empty field. At
// the end there is no line
static void test_read(void)
{
    FILE* file = file_of("  12 , \"A,B\" :X  \r\n\nlast");
    TEST(input_read(&test_in));
    TEST(number_is(12));
    TEST(string_is("A,B"));
    TEST(extra_is(":X"));
    bstring value = NULL;
    TEST(input_string(&value) == input_more);
    TEST(input_read(&test_in));
    TEST(string_is(""));
    TEST(input_string(&value) == input_more);
    TEST(!extra_is(""));
    TEST(input_read(&test_in));
    TEST(string_is("last"));
    TEST(!input_read(&test_in));
    fclose(file);
}


// Fields are separated by ',', may be empty, and keep the spaces after them;
// ':' ends the line for INPUT
static void test_fields(void)
{
    FILE* file = file_of("1,,3\n X Y ,\"\",Z:W\n1,\n");
    TEST(input_read(&test_in));
    TEST(number_is(1));
    TEST(number_is(0));
    TEST(number_is(3));
    TEST(!extra_is(""));
    TEST(input_read(&test_in));
    TEST(string_is("X Y "));
    TEST(string_is(""));
    TEST(string_is("Z"));
    TEST(extra_is(":W"));
    floating num;
    TEST(input_number(&num) == input_more);
    TEST(input_read(&test_in));
    TEST(number_is(1));
    TEST(extra_is(","));
    TEST(input_number(&num) == input_more);
    fclose(file);
}


// What cannot be read makes INPUT start again, and tells why: text after a
// closing quote, and a number that is not all of the field, or is in quotes
static void test_redo(void)
{
    FILE* file = file_of("\"X\" Y Z ,1\n12A  ,1\n\"5\"\n 1 2 E1 \n");
    bstring value = NULL;
    floating num;
    TEST(input_read(&test_in));
    TEST(redo_is(input_string(&value), input_after_quote, "Y Z"));
    TEST(input_read(&test_in));
    TEST(redo_is(input_number(&num), input_not_number, "12A"));
    TEST(input_read(&test_in));
    TEST(redo_is(input_number(&num), input_quoted_number, NULL));
    TEST(input_read(&test_in));
    TEST(number_is(120));
    fclose(file);
}


// Whether the next key is 'expect'
static bool key_is(const char* expect)
{
    bstring key = NULL;
    if (!input_key(&test_in, &key)) {
        return false;
    }
    bool same = equals_rz(bstr_getr(key), expect);
    bstr_release(key);
    return same;
}


// From a file, GET takes one character at a time, UTF-8 included. A newline,
// with or without a CR before it, is RETURN, CHR$(13), and 127 and 8 are
// DEL, CHR$(20). At the end there is no key
static void test_keys(void)
{
    FILE* file = file_of("Ab\r\nx\n\xC3\xA6\x7F\x08\r");
    TEST(key_is("A"));
    TEST(key_is("b"));
    TEST(key_is("\r"));
    TEST(key_is("x"));
    TEST(key_is("\r"));
    TEST(key_is("\xC3\xA6"));
    TEST(key_is("\x14"));
    TEST(key_is("\x14"));
    TEST(key_is("\r"));
    bstring key = NULL;
    TEST(!input_key(&test_in, &key));
    fclose(file);
}


void test_input(void)
{
    test_keys();
    test_read();
    test_fields();
    test_redo();
}
