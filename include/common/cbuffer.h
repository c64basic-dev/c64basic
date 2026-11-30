#ifndef COMMON_CBUFFER_H
#define COMMON_CBUFFER_H

// Outside the common module, <common.h> is included instead of this header
#if !defined(COMMON_MODULE) && !defined(COMMON_H)
    #error "Outside the common module, include <common.h>, not <common/...>"
#endif

#include <runtime.h>
#include <stddef.h>


// Growable buffer of characters
typedef struct {
    size_t  len;
    size_t  cap;
    char*   str;
} char_buffer;


// Capacity handling
void cbuf_init(char_buffer* buf, size_t cap);
void cbuf_free(char_buffer* buf);
void cbuf_reserve_total(char_buffer* buf, size_t total);
void cbuf_reserve_more(char_buffer* buf, size_t more);
void cbuf_reserve_one_more(char_buffer* buf);


// Access contents
size_t cbuf_len(const char_buffer* buf);
const char* cbuf_getz(char_buffer* buf);
char_range cbuf_getr(const char_buffer* buf);


// Allows user code to modify contents directly
char* cbuf_resize(char_buffer* buf, size_t len);
char* cbuf_modify(char_buffer* buf);


// Make content the empty string
void cbuf_clear(char_buffer* buf);


// Appending
void cbuf_putc(char_buffer* buf, char ch);
void cbuf_putz(char_buffer* buf, const char* str);
void cbuf_putn(char_buffer* buf, const char* str, size_t len);
void cbuf_putr(char_buffer* buf, char_range range);


// Make 'out' an output stream appending to 'buf'
void cbuf_ostream(ostream* out, char_buffer* buf);


// I/O
void cbuf_load_text(char_buffer* buf, const char* path);
void cbuf_load_bin(char_buffer* buf, const char* path);


#endif // COMMON_CBUFFER_H
