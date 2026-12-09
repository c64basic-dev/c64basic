#ifndef TEST_RUNTIME_H
#define TEST_RUNTIME_H


// Helpers for the tests
void test_sleep_ms(unsigned ms);


// Tests of the runtime, one per source file
void test_alloc(void);
void test_bstring(void);
void test_char(void);
void test_chars(void);
void test_clock(void);
void test_cmdline(void);
void test_error(void);
void test_fsys(void);
void test_dirdrive(void);
void test_init(void);
void test_input(void);
void test_memory(void);
void test_cpu(void);
void test_keyboard(void);
void test_ostream(void);
void test_pool(void);
void test_print(void);
void test_region(void);
void test_rnd(void);
void test_screen(void);
void test_stats(void);
void test_unicode(void);
void test_utf8(void);
void test_util(void);


#endif // TEST_RUNTIME_H
