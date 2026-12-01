#include <common/symtab.h>
#include <common/ustring.h>
#include <runtime.h>
#include <testing.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "test_common.h"


// An empty table finds nothing and can be freed, also twice
static void test_empty(void)
{
    symtab tab;
    symtab_init(&tab);
    TEST(symtab_count(&tab) == 0);
    TEST(symtab_find(&tab, ustr_get_z("A")) == NULL);
    symtab_free(&tab);
    symtab_free(&tab);
    TEST(symtab_count(&tab) == 0);
}


// Inserted symbols are found with their values, others are not
static void test_insert_find(void)
{
    int a, b, c;
    symtab tab;
    symtab_init(&tab);

    ustring ka = ustr_get_z("A");
    ustring kb = ustr_get_z("B$");
    ustring kc = ustr_get_z("AB");
    symtab_insert(&tab, ka, &a);
    symtab_insert(&tab, kb, &b);
    TEST(symtab_count(&tab) == 2);
    TEST(symtab_find(&tab, ka) == &a);
    TEST(symtab_find(&tab, kb) == &b);
    TEST(symtab_find(&tab, kc) == NULL);

    // Looked up by the same ustring, however it is obtained
    TEST(symtab_find(&tab, ustr_get_n("B$X", 2)) == &b);

    symtab_insert(&tab, kc, &c);
    TEST(symtab_count(&tab) == 3);
    TEST(symtab_find(&tab, kc) == &c);
    TEST(symtab_find(&tab, ka) == &a);

    symtab_free(&tab);
    TEST(symtab_count(&tab) == 0);
    TEST(symtab_find(&tab, ka) == NULL);
}


// Tables are independent of each other, as for the namespaces of BASIC
static void test_independent(void)
{
    int f, s;
    symtab floats, strings;
    symtab_init(&floats);
    symtab_init(&strings);

    ustring key = ustr_get_z("X");
    symtab_insert(&floats, key, &f);
    TEST(symtab_find(&strings, key) == NULL);
    symtab_insert(&strings, key, &s);
    TEST(symtab_find(&floats, key) == &f);
    TEST(symtab_find(&strings, key) == &s);

    symtab_free(&floats);
    TEST(symtab_find(&strings, key) == &s);
    symtab_free(&strings);
}


// Many symbols: the table grows, and every symbol keeps its value
static void test_many(void)
{
    enum { COUNT = 5000 };
    static ustring keys[COUNT];
    static int values[COUNT];
    char name[32];

    symtab tab;
    symtab_init(&tab);
    for (int i = 0; i < COUNT; ++i) {
        snprintf(name, sizeof(name), "V%d", i);
        keys[i] = ustr_get_z(name);
        TEST(symtab_find(&tab, keys[i]) == NULL);
        symtab_insert(&tab, keys[i], &values[i]);
    }
    TEST(symtab_count(&tab) == COUNT);
    TEST(tab.count * 4 <= tab.capacity * 3);
    for (int i = 0; i < COUNT; ++i) {
        TEST(symtab_find(&tab, keys[i]) == &values[i]);
    }
    TEST(symtab_find(&tab, ustr_get_z("not there")) == NULL);

    // Reuse after symtab_free()
    symtab_free(&tab);
    symtab_insert(&tab, keys[0], &values[0]);
    TEST(symtab_count(&tab) == 1);
    TEST(symtab_find(&tab, keys[0]) == &values[0]);
    TEST(symtab_find(&tab, keys[1]) == NULL);
    symtab_free(&tab);
}


// Enumeration gives all symbols, sorted by the text of the key
static void test_enumerate(void)
{
    symtab tab;
    symtab_init(&tab);
    TEST(symtab_enumerate(&tab) == NULL);

    // Inserted out of order; "A" before "AB", "A$" before "AB" ('$' < 'B'),
    // and "A\0" after "A" but before "A$"
    static const char* const names[] = { "B", "AB", "A$", "A", "C%", "B1" };
    static const char* const sorted[] = { "A", "A$", "AB", "B", "B1", "C%" };
    enum { COUNT = sizeof(names) / sizeof(names[0]) };
    int values[COUNT];
    for (size_t i = 0; i < COUNT; ++i) {
        symtab_insert(&tab, ustr_get_z(names[i]), &values[i]);
    }
    int nul_value;
    ustring nul_key = ustr_get_n("A\0", 2);
    symtab_insert(&tab, nul_key, &nul_value);

    symtab_entry* all = symtab_enumerate(&tab);
    TEST(all != NULL);
    TEST(symtab_count(&tab) == COUNT + 1);
    TEST(all[0].key == ustr_get_z("A"));
    TEST(all[1].key == nul_key);
    TEST(all[1].value == &nul_value);
    for (size_t i = 1; i < COUNT; ++i) {
        TEST(all[i + 1].key == ustr_get_z(sorted[i]));
    }
    for (size_t i = 0; i < COUNT + 1; ++i) {
        TEST(all[i].value == symtab_find(&tab, all[i].key));
    }
    xfree(all);

    // The table is unchanged
    TEST(symtab_count(&tab) == COUNT + 1);
    TEST(symtab_find(&tab, ustr_get_z("C%")) == &values[4]);

    symtab_free(&tab);
}


// Enumeration of a table that has grown
static void test_enumerate_many(void)
{
    enum { COUNT = 1000 };
    static int values[COUNT];
    char name[32];

    symtab tab;
    symtab_init(&tab);
    for (int i = COUNT - 1; i >= 0; --i) {
        snprintf(name, sizeof(name), "E%04d", i);
        symtab_insert(&tab, ustr_get_z(name), &values[i]);
    }
    symtab_entry* all = symtab_enumerate(&tab);
    for (int i = 0; i < COUNT; ++i) {
        snprintf(name, sizeof(name), "E%04d", i);
        TEST(all[i].key == ustr_get_z(name));
        TEST(all[i].value == &values[i]);
    }
    xfree(all);
    symtab_free(&tab);
}


// Find or insert: one call either finds the value or adds the key
static void test_find_or_insert(void)
{
    int a, b;
    symtab tab;
    symtab_init(&tab);

    ustring ka = ustr_get_z("FN_A");
    void** slot = symtab_find_or_insert(&tab, ka);
    TEST(slot != NULL);
    TEST(*slot == NULL);
    TEST(symtab_count(&tab) == 1);
    *slot = &a;
    TEST(symtab_find(&tab, ka) == &a);

    // Found the second time, and not added again
    slot = symtab_find_or_insert(&tab, ka);
    TEST(*slot == &a);
    TEST(symtab_count(&tab) == 1);

    // Mixed with symtab_insert(), and through growth of the table
    ustring kb = ustr_get_z("FN_B");
    symtab_insert(&tab, kb, &b);
    TEST(*symtab_find_or_insert(&tab, kb) == &b);
    char name[32];
    for (int i = 0; i < 100; ++i) {
        snprintf(name, sizeof(name), "X%d", i);
        slot = symtab_find_or_insert(&tab, ustr_get_z(name));
        TEST(*slot == NULL);
        *slot = &a;
    }
    TEST(symtab_count(&tab) == 102);
    TEST(*symtab_find_or_insert(&tab, ka) == &a);
    TEST(*symtab_find_or_insert(&tab, kb) == &b);
    TEST(symtab_count(&tab) == 102);

    symtab_free(&tab);
}


// Find a new ustring whose hash puts it in slot 'slot' of a table with
// 'capacity' slots; 'n' makes the names distinct
static ustring key_for_slot(size_t slot, size_t capacity, int* n)
{
    char name[32];
    for (;;) {
        snprintf(name, sizeof(name), "W%d", (*n)++);
        if ((ustr_hash(range_z(name)) & (capacity - 1)) == slot) {
            return ustr_get_z(name);
        }
    }
}


// A chain that starts in the last slot wraps around to the first slots
static void test_wrap_around(void)
{
    int v1, v2, v3;
    int n = 0;
    symtab tab;
    symtab_init(&tab);

    // The first symbol makes the table; it must not take the slots we test
    ustring first = key_for_slot(7, 16, &n);
    symtab_insert(&tab, first, &v1);
    size_t capacity = tab.capacity;
    TEST(capacity == 16);

    ustring last1 = key_for_slot(capacity - 1, capacity, &n);
    ustring last2 = key_for_slot(capacity - 1, capacity, &n);
    ustring zero  = key_for_slot(0, capacity, &n);
    symtab_insert(&tab, last1, &v1);
    symtab_insert(&tab, last2, &v2);
    symtab_insert(&tab, zero, &v3);
    TEST(tab.capacity == capacity);

    // last2 wrapped around to slot 0, which pushed zero on to slot 1
    TEST(tab.slots[capacity - 1].key == last1);
    TEST(tab.slots[0].key == last2);
    TEST(tab.slots[1].key == zero);

    TEST(symtab_find(&tab, last1) == &v1);
    TEST(symtab_find(&tab, last2) == &v2);
    TEST(symtab_find(&tab, zero) == &v3);
    TEST(*symtab_find_or_insert(&tab, zero) == &v3);
    TEST(symtab_count(&tab) == 4);

    // A key that hashes to the last slot, but is not there, is not found
    // after the search has wrapped around
    TEST(symtab_find(&tab, key_for_slot(capacity - 1, capacity, &n)) == NULL);

    symtab_free(&tab);
}


void test_symtab(void)
{
    test_empty();
    test_insert_find();
    test_independent();
    test_many();
    test_enumerate();
    test_enumerate_many();
    test_find_or_insert();
    test_wrap_around();
}
