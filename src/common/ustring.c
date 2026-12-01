#include <common/init.h>
#include <common/ustring.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>


// Number of slots in the table when the first string is added
#define INITIAL_CAPACITY 256


// FNV-1a, folded to the width of size_t
size_t ustr_hash(char_range str)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < str.len; ++i) {
        hash ^= (unsigned char)str.str[i];
        hash *= UINT64_C(1099511628211);
    }
#if SIZE_MAX < UINT64_MAX
    hash ^= hash >> 32;
#endif
    return (size_t)hash;
}


// Test if 's' has the value 'str' with hash 'hash'
static bool same(ustring s, char_range str, size_t hash)
{
    return s->hash == hash
        && s->text.len == str.len
        && (str.len == 0 || memcmp(s->text.str, str.str, str.len) == 0);
}


// Put 's' in the first free slot of its chain; it must not be there already
static void insert(ustring s)
{
    size_t mask = common.ustr.capacity - 1;
    size_t i = s->hash & mask;
    while (common.ustr.slots[i]) {
        i = (i + 1) & mask;
    }
    common.ustr.slots[i] = s;
}


// Make room for one more string
static void grow_if_full(void)
{
    if ((common.ustr.count + 1) * 4 <= common.ustr.capacity * 3) {
        return;
    }
    ustring* old_slots    = common.ustr.slots;
    size_t   old_capacity = common.ustr.capacity;
    common.ustr.capacity = old_capacity ? alloc_mul(old_capacity, 2) : INITIAL_CAPACITY;
    common.ustr.slots    = xcalloc_array(ustring, common.ustr.capacity);
    for (size_t i = 0; i < old_capacity; ++i) {
        if (old_slots[i]) {
            insert(old_slots[i]);
        }
    }
    xfree(old_slots);
}


// Create new unique string in permanent memory, with the text right after it
static ustring create(char_range str, size_t hash)
{
    size_t size = sizeof(uniq_string) + str.len + 1;
    if (size < str.len) {
        out_of_memory();
    }
    uniq_string* s = (uniq_string*)region_alloc(&runtime.permanent, size);
    char* text = (char*)(s + 1);
    if (str.len) {
        memcpy(text, str.str, str.len);
    }
    // The region zero-initializes, so text[str.len] is already '\0'
    s->text = range_n(text, str.len);
    s->hash = hash;
    return s;
}


ustring ustr_get_r(char_range str)
{
    size_t hash = ustr_hash(str);
    if (common.ustr.capacity) {
        size_t mask = common.ustr.capacity - 1;
        for (size_t i = hash & mask; common.ustr.slots[i]; i = (i + 1) & mask) {
            if (same(common.ustr.slots[i], str, hash)) {
                return common.ustr.slots[i];
            }
        }
    }
    grow_if_full();
    ustring s = create(str, hash);
    insert(s);
    ++common.ustr.count;
    return s;
}


ustring ustr_get_n(const char* str, size_t len)
{
    return ustr_get_r(range_n(str, len));
}


ustring ustr_get_z(const char* str)
{
    return ustr_get_r(range_z(str));
}
