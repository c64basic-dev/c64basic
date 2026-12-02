#ifndef COMMON_SYMTAB_H
#define COMMON_SYMTAB_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include "ustring.h"
#include <stddef.h>


// Symbol table: maps a ustring to a value owned by the user. The key is
// compared by pointer and hashed by its precomputed hash. A value must not be
// NULL, since symtab_find() uses NULL for "not found". Symbols cannot be
// removed one by one; symtab_free() empties the whole table


// Entry of the table; as a slot in the table, it is empty when 'key' is NULL
typedef struct {
    ustring key;
    void*   value;
} symtab_entry;


// The table: 'capacity' is 0 or a power of two, and the table is kept at most
// 3/4 full
typedef struct {
    symtab_entry* slots;
    size_t       capacity;
    size_t       count;
} symtab;


// Set up empty table, and release the memory of the table (not the values),
// leaving it empty and ready for reuse
void symtab_init(symtab* tab);
void symtab_free(symtab* tab);


// Value of 'key', or NULL if not in the table
void* symtab_find(const symtab* tab, ustring key);


// Add 'key' with 'value'. It is an internal error if 'key' is already in the
// table, so use symtab_find() first
void symtab_insert(symtab* tab, ustring key, void* value);


// Pointer to the value of 'key'. If 'key' was not in the table it is added,
// and the value is NULL: the caller must then store a non-NULL value through
// the pointer. The pointer is valid until the next call that adds to the table
void** symtab_find_or_insert(symtab* tab, ustring key);


// All symbols in a new array of symtab_count() elements, sorted by the text
// of the key, byte by byte, with a shorter key before a longer one it begins.
// The caller releases the array with xfree(). NULL if the table is empty
symtab_entry* symtab_enumerate(const symtab* tab);


// Number of symbols in the table
static inline size_t symtab_count(const symtab* tab)
{
    return tab->count;
}


// Maps a name to normalized so eg. 'Az' becomes the same as 'az'. As on the
// C64, only the first two characters count, so 'ABC' is the same as 'AB'.
// Longer significant names, if they come, are to be handled here
ustring normalize(ustring used_name);


#endif // COMMON_SYMTAB_H
