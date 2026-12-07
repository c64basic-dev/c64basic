#include <runtime/alloc.h>
#include <runtime/drive.h>
#include <runtime/util.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>


// What every backend of the drive interface shares


RT_STATIC void drive_directory_free(drive_directory* dir)
{
    for (size_t i = 0; i < dir->count; ++i) {
        xfree(dir->entries[i].name);
    }
    xfree(dir->entries);
    xfree(dir->name);
    xfree(dir->id);
    dir->name = NULL;
    dir->id = NULL;
    dir->entries = NULL;
    dir->count = 0;
    dir->free = 0;
}


// Order of two entries for qsort(), by name
static int drive_compare_entries(const void* a, const void* b)
{
    return strcmp(((const drive_entry*)a)->name, ((const drive_entry*)b)->name);
}


RT_STATIC void drive_directory_sort(drive_directory* dir)
{
    if (dir->count > 1) {
        qsort(dir->entries, dir->count, sizeof(drive_entry), drive_compare_entries);
    }
}
