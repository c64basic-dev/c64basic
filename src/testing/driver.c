#include <testing.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


// Allocate and register new named test, other members are nul-initialized
static testing_case* new_test(const char* name)
{
    testing_case* test = (testing_case*)testing_calloc(1, sizeof(testing_case));
    test->name = name;
    if (testing.first) {
        testing.last->next = test;
    } else {
        testing.first = test;
    }
    testing.last = test;
    return test;
}


// Add new test function with name
void testing_add(const char* name, testing_fn* impl)
{
    testing_case* test = new_test(name);
    test->impl = impl;
}


// Add named list of test names
// 'list' is a comma separated list of test names (no spaces)
void testing_add_list(const char* name, const char* list)
{
    testing_case* test = new_test(name);
    test->list = list;
}


static void run_test(testing_case* test);


// Run all tests once
static void run_all_tests(void)
{
    if (testing.verbose) {
        printf("%s: Running all tests...\n", testing.ego);
    }
    for (testing_case* test = testing.first; test; test = test->next) {
        run_test(test);
    }
}


// Run test by name if not done already
static void run_test_by_name(const char* name)
{
    for (testing_case* test = testing.first; test; test = test->next) {
        if (strcmp(name, test->name) == 0) {
            run_test(test);
            return;
        }
    }
    testing_panic("No such test: %s", name);
}


// Run test if not done already
static void run_test(testing_case* test)
{
    if (test->used) {
        return;
    }
    test->used = true;
    if (testing.verbose) {
        printf("%s: %s\n", testing.ego, test->name);
    }

    if (test->list) {
        const char* list  = test->list;
        while (list[0]) {
            const char* comma = strchr(list, ',');
            if (comma) {
                char name[128];
                size_t len = (size_t)(comma - list);
                TEST(len < sizeof(name));
                memcpy(name, list, len);
                name[len] = '\0';
                run_test_by_name(name);
                list = comma + 1;
            } else {
                run_test_by_name(list);
                list = "";
            }
        }
    }

    if (test->impl) {
        test->impl();
        ++testing.good;
    }
}


// Run all added tests
int testing_go(void)
{
    TEST(testing.ego);
    bool options = true;
    bool any = false;
    for (size_t i = 1; i < testing.argc; ++i) {
        const char* arg = testing.argv[i];
        if (options && arg[0] == '-' && arg[1]) {
            if (strcmp(arg, "--") == 0) {
                options = false;
            } else if (strcmp(arg, "-v") == 0) {
                testing.verbose = true;
            } else {
                testing_panic("Bad option: %s", arg);
            }
        } else {
            run_test_by_name(arg);
            any = true;
        }
    }
    if (!any) {
        run_all_tests();
    }
    if (testing.good == 0) {
        testing_panic("Nothing to do");
    }
    return EXIT_SUCCESS;
}
