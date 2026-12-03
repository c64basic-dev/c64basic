#ifndef TEST_COMMON_H
#define TEST_COMMON_H

#include <common/cbuffer.h>


// Create pathname of a temporary file used while testing
void make_temp_path(char_buffer* path, const char* test_name);


// Tests of the common library, one per source file
void test_cbuffer(void);
void test_char(void);
void test_chars(void);
void test_cmdline(void);
void test_filename(void);
void test_io(void);
void test_message(void);
void test_petscii(void);
void test_process(void);
void test_prog(void);
void test_symtab(void);
void test_ustring(void);


#endif // TEST_COMMON_H
