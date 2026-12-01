#include <ast/init.h>
#include <ast/types.h>
#include <common.h>
#include <runtime.h>
#include <stddef.h>


static char* copy_first_line(mem_region* region, const char* str)
{
    const char* end = skip_to_eol(str);
    size_t len = end - str;
    return region_copy_n(region, str, len);
}


// Deallocate everything if self-contained
void ast_free_line(ast_line* line)
{
    if (line && line->region == &line->internal) {
        // The region lives inside its own first block, so free a copy
        mem_region internal = line->internal;
        region_free_all(&internal);
    }
}


// Construct new 'ast_line'. Use region==NULL to make it completely self-contained
ast_line* ast_new_line(mem_region* region, const char* source)
{
    ast_line* line;
    
    if (region == NULL) {
        mem_region internal;
        region_init(&internal, 1024);
        line = region_object(&internal, ast_line);
        line->internal = internal;
        line->region = &line->internal;
    } else {
        line = region_object(region, ast_line);
        line->region = region;
    }
    line->lineno = NO_LINE_NUMBER;
    line->source = copy_first_line(line->region, source);

    return line;
}
