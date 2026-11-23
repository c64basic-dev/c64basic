#ifndef TESTING_H
#define TESTING_H

#include <stdbool.h>
#include <stddef.h>


// Like assert() but always enabled
#define TEST(expr) ((expr) ? (void)0 : testing_failed(__FILE__, __LINE__, #expr))


// Function implementing a test
typedef void testing_fn(void);


// A single test case
typedef struct testing_case testing_case;
struct testing_case {
    testing_case* next;
    const char*   name;
    testing_fn*   impl;
    const char*   list;
    bool          used;
};


// Global data
typedef struct {
    const char*   ego;
    bool          verbose;
    testing_case* first;
    testing_case* last;
    size_t        good;
    size_t        argc;
    char**        argv;
} testing_data;


// util.c
void testing_panic(const char* format, ...);
void testing_out_of_memory(void);
void* testing_calloc(size_t num, size_t size);


// failed.c
void testing_failed(const char* file, int line, const char* expr);


// driver.c
void testing_add(const char* name, testing_fn* impl);
void testing_add_list(const char* name, const char* list);
int testing_go(void);


// init.c
extern testing_data testing;
void init_testing(const char* ego, int argc, char* argv[]);


#endif // TESTING_H
