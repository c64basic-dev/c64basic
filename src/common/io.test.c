#include <common/cbuffer.h>
#include <common/init.h>
#include <common/io.h>
#include <common/message.h>
#include <runtime.h> // IWYU pragma: keep (FSYS_MICROSOFT is only tested by #ifdef)
#include <testing.h>
#include <setjmp.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "test_common.h"


// Binary test data: every byte value, so that nothing is translated or lost
static unsigned char bin_data[256];


// Text test data, and how it is stored in a file written in text mode
static const char text_data[] = "line 1\nline 2\n";
#ifdef FSYS_MICROSOFT
    static const char text_stored[] = "line 1\r\nline 2\r\n";
#else
    static const char text_stored[] = "line 1\nline 2\n";
#endif


// Test if a file exists, without using the io module
static bool file_exists(const char* path)
{
    FILE* fp = fopen(path, "rb");
    if (fp) {
        fclose(fp);
        return true;
    }
    return false;
}


// Opening with io_closed opens nothing; closing is harmless when not open
static void test_closed(const char* path)
{
    io_file file;
    io_open(&file, path, io_closed);
    TEST(file.mode == io_closed);
    TEST(file.fp == NULL);
    TEST(file.path == path);
    TEST(io_open(&file, path, io_closed));
    io_close(&file);
    io_close(&file);
    io_close(NULL);
    TEST(file.fp == NULL);
}


// Write all byte values in binary mode and read them back
static void test_binary(const char* path)
{
    for (size_t i = 0; i < sizeof(bin_data); ++i) {
        bin_data[i] = (unsigned char)(255 - i);
    }

    io_file file;
    io_open(&file, path, io_write_bin);
    TEST(file.mode == io_write_bin);
    TEST(file.fp != NULL);
    TEST(io_write(&file, bin_data, 100) == 100);
    TEST(io_write(&file, bin_data + 100, sizeof(bin_data) - 100) == sizeof(bin_data) - 100);
    io_close(&file);
    TEST(file.mode == io_closed);
    TEST(file.fp == NULL);

    io_open(&file, path, io_read_bin);
    io_seek_end(&file);
    TEST(io_tell(&file) == sizeof(bin_data));
    io_seek_begin(&file);
    TEST(io_tell(&file) == 0);

    unsigned char got[sizeof(bin_data) + 10];
    memset(got, 0, sizeof(got));
    TEST(io_read_exact(&file, got, 10) == 10);
    TEST(io_tell(&file) == 10);
    TEST(io_read(&file, got + 10, sizeof(got) - 10) == sizeof(bin_data) - 10);
    TEST(memcmp(got, bin_data, sizeof(bin_data)) == 0);
    TEST(io_read(&file, got, sizeof(got)) == 0);
    io_close(&file);
}


// Write text in text mode; it reads back unchanged in text mode, and with
// the host's line endings in binary mode
static void test_text(const char* path)
{
    size_t text_len = sizeof(text_data) - 1;
    size_t stored_len = sizeof(text_stored) - 1;

    io_file file;
    io_open(&file, path, io_write_text);
    TEST(io_write(&file, text_data, text_len) == text_len);
    io_close(&file);

    char got[64];
    io_open(&file, path, io_read_text);
    TEST(io_read(&file, got, sizeof(got)) == text_len);
    TEST(memcmp(got, text_data, text_len) == 0);
    io_close(&file);

    io_open(&file, path, io_read_bin);
    io_seek_end(&file);
    TEST(io_tell(&file) == stored_len);
    io_seek_begin(&file);
    TEST(io_read(&file, got, sizeof(got)) == stored_len);
    TEST(memcmp(got, text_stored, stored_len) == 0);
    io_close(&file);
}


// Switch an open file from writing to reading, and reopen a closed file
static void test_reopen(const char* path)
{
    io_file file;
    io_open(&file, path, io_write_bin);
    TEST(io_write(&file, "abc", 3) == 3);
    io_reopen(&file, io_read_bin);
    TEST(file.mode == io_read_bin);
    TEST(file.path == path);

    char got[8];
    TEST(io_read(&file, got, sizeof(got)) == 3);
    TEST(memcmp(got, "abc", 3) == 0);
    io_close(&file);

    // Documented: a file that is not open is opened with io_open()
    io_reopen(&file, io_read_bin);
    TEST(file.mode == io_read_bin);
    TEST(file.fp != NULL);
    TEST(io_read(&file, got, sizeof(got)) == 3);
    io_close(&file);
}


// With io_missing_ok, a file that does not exist is not an error. The flag
// is not kept in the mode of an open file
static void test_missing_ok(const char* path, const char* missing)
{
    io_file file;
    TEST(!file_exists(missing));
    TEST(!io_open(&file, missing, io_read_bin | io_missing_ok));
    TEST(file.mode == io_closed);
    TEST(file.fp == NULL);
    TEST(file.path == missing);
    io_close(&file);

    TEST(io_open(&file, path, io_read_bin | io_missing_ok));
    TEST(file.mode == io_read_bin);
    TEST(file.fp != NULL);
    io_close(&file);
}


// Messages are written here while testing errors
static char_buffer written;


// Errors are reported with msg_error(), and the file is closed before the
// error goes on at common.on_error
static void test_errors(const char* path, const char* missing)
{
    cbuf_init(&written, 0);
    msg_capture(&written);
    jmp_buf here;
    jmp_buf* outer = common.on_error;
    common.on_error = &here;
    common.interactive = true;

    // A file that does not exist, without io_missing_ok. 'file' is static,
    // as a local changed after setjmp() is indeterminate after longjmp()
    static io_file file;
    if (setjmp(here) == 0) {
        io_open(&file, missing, io_read_bin);
        TEST(false);    // Not reached
    }
    TEST(file.mode == io_closed);
    TEST(file.fp == NULL);
    TEST(cbuf_len(&written) > 0);
    cbuf_clear(&written);

    // Reading past the end with io_read_exact()
    char got[8];
    io_open(&file, path, io_read_bin);
    if (setjmp(here) == 0) {
        io_read_exact(&file, got, sizeof(got));
        TEST(false);    // Not reached
    }
    TEST(file.mode == io_closed);
    TEST(file.fp == NULL);
    TEST(cbuf_len(&written) > 0);
    io_close(&file);    // Harmless after an error

    common.interactive = false;
    common.on_error = outer;
    msg_release();
    cbuf_free(&written);
}


// Remove the file
static void test_remove(const char* path)
{
    TEST(file_exists(path));
    io_remove(path);
    TEST(!file_exists(path));
}


void test_io(void)
{
    char_buffer buf;
    make_temp_path(&buf, "io");
    const char* path = cbuf_getz(&buf);
    char_buffer missing_buf;
    make_temp_path(&missing_buf, "io-missing");
    const char* missing = cbuf_getz(&missing_buf);

    test_closed(path);
    test_binary(path);
    test_text(path);
    test_reopen(path);
    test_missing_ok(path, missing);
    test_errors(path, missing);
    test_remove(path);

    cbuf_free(&missing_buf);
    cbuf_free(&buf);
}
