#include "features.h"   // IWYU pragma: keep (must come first)

#include <runtime.h>
#include <testing.h>
#include <time.h>
#include "test_runtime.h"

#ifdef _WIN32
    #include <windows.h>
#endif


// Wait at least 'ms' milliseconds without using the processor
void test_sleep_ms(unsigned ms)
{
#ifdef _WIN32
    Sleep(ms);
#else
    struct timespec left;
    left.tv_sec  = (time_t)(ms / 1000);
    left.tv_nsec = (long)(ms % 1000) * 1000000L;
    while (nanosleep(&left, &left) != 0) {
        // Interrupted by a signal: sleep the rest
    }
#endif
}


int main(int argc, char* argv[])
{
    init_testing("test_runtime", argc, argv);
    init_runtime(argc, argv);
    testing_add("init", test_init);
    testing_add("util", test_util);
    testing_add("alloc", test_alloc);
    testing_add("char", test_char);
    testing_add("chars", test_chars);
    testing_add("clock", test_clock);
    testing_add("dirdrive", test_dirdrive);
    testing_add("fsys", test_fsys);
    testing_add("input", test_input);
    testing_add("keyboard", test_keyboard);
    testing_add("memory", test_memory);
    testing_add("cpu", test_cpu);
    testing_add("cmdline", test_cmdline);
    testing_add("error", test_error);
    testing_add("ostream", test_ostream);
    testing_add("print", test_print);
    testing_add("bstring", test_bstring);
    testing_add("pool", test_pool);
    testing_add("region", test_region);
    testing_add("rnd", test_rnd);
    testing_add("screen", test_screen);
    testing_add("stats", test_stats);
    testing_add("unicode", test_unicode);
    testing_add("utf8", test_utf8);
    return testing_go();
}
