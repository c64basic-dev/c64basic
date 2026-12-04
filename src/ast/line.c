#include <ast/init.h>
#include <ast/types.h>
#include <common.h>
#include <runtime.h>
#include <assert.h>
#include <stddef.h>


// Copy of 'str' up to the end of its first line, in 'region'
static char* copy_first_line(mem_region* region, const char* str)
{
    const char* end = skip_to_eol(str);
    size_t len = end - str;
    return region_copy_n(region, str, len);
}


// Free a line and all its nodes, if it has its own region
void ast_free_line(ast_line* line)
{
    if (line && line->region == &line->internal) {
        // The region lives inside its own first block, so free a copy
        mem_region internal = line->internal;
        region_free_all(&internal);
    }
}


// Create a line in 'region', or, if it is NULL, in a region of its own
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
    line->listing = NULL;
    line->source = copy_first_line(line->region, source);

    return line;
}


// Start building 'line'
void ast_begin_line(ast_line* line)
{
    assert(line);
    assert(!ast.build.line);    // Building a line already, or not recovered
    ast.build.region = line->region;
    ast.build.line = line;
}


// Stop building the line from ast_begin_line()
void ast_end_line(void)
{
    assert(ast.build.line);
    ast.build.region = NULL;
    ast.build.line = NULL;
}
