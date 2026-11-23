#include <testing.h>
#include <stddef.h>


// Global data
testing_data testing;


// Initialize module
void init_testing(const char* ego, int argc, char* argv[])
{
    testing.ego  = ego;
    if (argc > 0) {
        testing.argc = (size_t)argc;
        testing.argv = argv;
    }
    if (testing.ego == NULL || testing.ego[0] == '\0') {
        testing.ego = "testing";
    }
}
