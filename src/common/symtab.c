#include <common/symtab.h>
#include <common/ustring.h>
#include <runtime.h>
#include <assert.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>


// Number of slots when the first symbol is added
#define INITIAL_CAPACITY 16


// Initialize empty table
void symtab_init(symtab* tab)
{
    tab->slots    = NULL;
    tab->capacity = 0;
    tab->count    = 0;
}


// Release the slots; the values belong to the user
void symtab_free(symtab* tab)
{
    xfree(tab->slots);
    symtab_init(tab);
}


void* symtab_find(const symtab* tab, ustring key)
{
    assert(key);
    if (tab->capacity == 0) {
        return NULL;
    }
    size_t mask = tab->capacity - 1;
    for (size_t i = key->hash & mask; tab->slots[i].key; i = (i + 1) & mask) {
        if (tab->slots[i].key == key) {
            return tab->slots[i].value;
        }
    }
    return NULL;
}


// Put 'key' in the first free slot of its chain, and return that slot
static symtab_entry* put(symtab* tab, ustring key, void* value)
{
    size_t mask = tab->capacity - 1;
    size_t i = key->hash & mask;
    while (tab->slots[i].key) {
        assert(tab->slots[i].key != key);
        i = (i + 1) & mask;
    }
    tab->slots[i].key   = key;
    tab->slots[i].value = value;
    return &tab->slots[i];
}


// Make room for one more symbol
static void grow_if_full(symtab* tab)
{
    if ((tab->count + 1) * 4 <= tab->capacity * 3) {
        return;
    }
    symtab_entry* old_slots    = tab->slots;
    size_t       old_capacity = tab->capacity;
    tab->capacity = old_capacity ? alloc_mul(old_capacity, 2) : INITIAL_CAPACITY;
    tab->slots    = xcalloc_array(symtab_entry, tab->capacity);
    for (size_t i = 0; i < old_capacity; ++i) {
        if (old_slots[i].key) {
            put(tab, old_slots[i].key, old_slots[i].value);
        }
    }
    xfree(old_slots);
}


void symtab_insert(symtab* tab, ustring key, void* value)
{
    assert(key);
    assert(value);
    assert(symtab_find(tab, key) == NULL);
    grow_if_full(tab);
    put(tab, key, value);
    ++tab->count;
}


void** symtab_find_or_insert(symtab* tab, ustring key)
{
    assert(key);
    if (tab->capacity) {
        size_t mask = tab->capacity - 1;
        for (size_t i = key->hash & mask; tab->slots[i].key; i = (i + 1) & mask) {
            if (tab->slots[i].key == key) {
                return &tab->slots[i].value;
            }
        }
    }
    grow_if_full(tab);
    ++tab->count;
    return &put(tab, key, NULL)->value;
}


// Order of two slots for qsort(), by the text of their keys
static int compare_slots(const void* p1, const void* p2)
{
    char_range t1 = ((const symtab_entry*)p1)->key->text;
    char_range t2 = ((const symtab_entry*)p2)->key->text;
    size_t len = t1.len < t2.len ? t1.len : t2.len;
    int cmp = len ? memcmp(t1.str, t2.str, len) : 0;
    if (cmp == 0 && t1.len != t2.len) {
        cmp = t1.len < t2.len ? -1 : 1;
    }
    return cmp;
}


symtab_entry* symtab_enumerate(const symtab* tab)
{
    if (tab->count == 0) {
        return NULL;
    }
    symtab_entry* all = xmalloc_array(symtab_entry, tab->count);
    size_t n = 0;
    for (size_t i = 0; i < tab->capacity; ++i) {
        if (tab->slots[i].key) {
            all[n++] = tab->slots[i];
        }
    }
    assert(n == tab->count);
    qsort(all, n, sizeof(symtab_entry), compare_slots);
    return all;
}


ustring normalize(ustring used_name)
{
    assert(used_name->text.len > 0);
    char buf[2];
    buf[0] = to_upper(used_name->text.str[0]);
    if (used_name->text.len == 1) {
        return ustr_get_n(buf, 1);
    } else {
        buf[1] = to_upper(used_name->text.str[1]);
        return ustr_get_n(buf, 2);
    }
}


