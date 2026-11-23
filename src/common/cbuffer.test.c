#include <common/cbuffer.h>
#include <common/io.h>
#include <runtime/chars.h>
#include <testing.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "test_common.h"


// Test if all characters are 'ch'
static bool is_all(const char* str, size_t len, char ch)
{
    for (size_t i = 0; i < len; ++i) {
        if (str[i] != ch) {
            return false;
        }
    }
    return true;
}


// Test if buffer growth works as expected
static void test_allocation(void)
{
    char_buffer buf;

    cbuf_init(&buf, 0);
    TEST(equals_zz(cbuf_getz(&buf), ""));
    TEST(buf.len == 0);
    TEST(buf.cap == 0);

    cbuf_putc(&buf, 'a');
    size_t min_capacity = buf.cap; // MIN_CAPACITY from cbuffer.c
    TEST(buf.len == 1);
    TEST(buf.cap == min_capacity);
    while (cbuf_len(&buf) < min_capacity) {
        cbuf_putc(&buf, 'a');
    }
    TEST(buf.cap == min_capacity);

    cbuf_putc(&buf, 'b');
    TEST(buf.len == min_capacity + 1);
    TEST(buf.cap == min_capacity * 2);
    while (cbuf_len(&buf) < min_capacity * 2) {
        cbuf_putc(&buf, 'b');
    }
    TEST(buf.cap == min_capacity * 2);

    cbuf_putc(&buf, 'c');
    TEST(buf.len == min_capacity * 2 + 1);
    TEST(buf.cap == min_capacity * 4);

    const char* got = cbuf_getz(&buf);
    TEST(is_all(got, min_capacity, 'a'));
    TEST(is_all(got + min_capacity, min_capacity, 'b'));
    TEST(got[min_capacity * 2] == 'c');

    cbuf_free(&buf);

    cbuf_init(&buf, 1024);
    TEST(buf.len == 0);
    TEST(buf.cap == 1024);
    memset(buf.str, 42, 1024);
    cbuf_free(&buf);
}


// Test cbuf_put*() and related getters
static void test_putting(void)
{
    char_buffer buf;

    cbuf_init(&buf, 0);
    TEST(buf.cap == 0);
    TEST(buf.len == 0);
    TEST(buf.str == NULL);
    cbuf_putc(&buf, '<');
    cbuf_putz(&buf, "this");
    cbuf_putn(&buf, " isn't", 3);
    cbuf_putr(&buf, range_n(" a test>>>>", 8));
    TEST(equals_zz(cbuf_getz(&buf), "<this is a test>"));
    TEST(cbuf_len(&buf) == 16);

    cbuf_clear(&buf);
    cbuf_putz(&buf, "foo");
    TEST(equals_zz(cbuf_getz(&buf), "foo"));
    TEST(cbuf_len(&buf) == 3);

    cbuf_clear(&buf);
    cbuf_putz(&buf, "fOO");
    char* str = cbuf_resize(&buf, 6);
    TEST(cbuf_len(&buf) == 6);
    str[1] = 'O';
    memcpy(str + 3, "bar", 3);
    TEST(equals_rz(cbuf_getr(&buf), "fOObar"));
    TEST(str == cbuf_modify(&buf));

    cbuf_free(&buf);
    TEST(buf.cap == 0);
    TEST(buf.len == 0);
    TEST(buf.str == NULL);
}


// Test file I/O
static void test_cbuf_io(const char* path)
{
    static const char hobbit_poem_str[] =
        "Old fat spider spinning in a tree!\n"
        "Old fat spider can't see me!\n"
        "Attercop! Attercop!\n"
        "Won't you stop,\n"
        "Stop your spinning and look for me?\n"
    ;

    static const size_t hobbit_poem_len = sizeof(hobbit_poem_str) - 1;

    io_file     file;
    char_buffer text;

    cbuf_init(&text, 1024);

    io_open(&file, path, io_write_text);
    io_write(&file, hobbit_poem_str, hobbit_poem_len);
    io_close(&file);
    cbuf_load_text(&text, path);
    TEST(cbuf_len(&text) == hobbit_poem_len);
    TEST(equals_zn(hobbit_poem_str, cbuf_getz(&text), hobbit_poem_len));

    io_open(&file, path, io_write_bin);
    io_write(&file, hobbit_poem_str, hobbit_poem_len + 1);
    io_close(&file);
    cbuf_load_bin(&text, path);
    TEST(cbuf_len(&text) == hobbit_poem_len + 1);
    TEST(memcmp(hobbit_poem_str, cbuf_getz(&text), hobbit_poem_len + 1) == 0);

    cbuf_free(&text);
    io_remove(path);
}


void test_cbuffer(void)
{
    test_putting();
    test_allocation();

    char_buffer path_buf;
    make_temp_path(&path_buf, "cbuffer");
    const char* path = cbuf_getz(&path_buf);
    test_cbuf_io(path);
    cbuf_free(&path_buf);
}
