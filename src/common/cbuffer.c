#include <common/cbuffer.h>
#include <common/io.h>
#include <runtime.h>
#include <assert.h>
#include <stddef.h>
#include <string.h>


// Smallest capacity allocated by cbuf_reserve_total()
// Must be a power of two
#define MIN_CAPACITY 256


// Initialize empty buffer with initial capacity (0 means default)
void cbuf_init(char_buffer* buf, size_t cap)
{
    memset(buf, 0, sizeof(*buf));
    if (cap) {
        assert(is_power_of_two(cap));
        buf->str = xmalloc_array(char, cap);
        buf->cap = cap;
    }
}


// Release the memory and leave the buffer empty
void cbuf_free(char_buffer* buf)
{
    xfree(buf->str);
    buf->len = 0;
    buf->cap = 0;
    buf->str = NULL;
}


// Make capacity bigger, keeping the content
static inline void cbuf_grow(char_buffer* buf)
{
    assert(buf->cap);
    size_t cap = buf->cap << 1;
    buf->str = (char*)xrealloc(buf->str, cap);
    buf->cap = cap;
}


// Make room for at least 'total' characters totally, keeping the content
void cbuf_reserve_total(char_buffer* buf, size_t total)
{
    if (total > buf->cap) {
        size_t cap = buf->cap ? buf->cap : MIN_CAPACITY;
        while (total > cap) {
            cap <<= 1;
            if (cap == 0) {
                out_of_memory();
            }
        }
        char* str = xmalloc_array(char, cap);
        if (buf->len) {
            memcpy(str, buf->str, buf->len);
        }
        xfree(buf->str);
        buf->cap = cap;
        buf->str = str;
    }
}


// Make room for at least 'more' characters, keeping the content
void cbuf_reserve_more(char_buffer* buf, size_t more)
{
    size_t need = buf->len + more;
    if (need < more) {
        out_of_memory();
    }
    cbuf_reserve_total(buf, need);
}


// Make room for at least 1 more characters, keeping the content
void cbuf_reserve_one_more(char_buffer* buf)
{
    if (buf->len == buf->cap) {
        if (buf->cap) {
            cbuf_grow(buf);
        } else {
            buf->cap = MIN_CAPACITY;
            buf->str = xmalloc_array(char, buf->cap);
        }
    }
}


// Get string length
size_t cbuf_len(const char_buffer* buf)
{
    return buf->len;
}


// Get as nul-terminated string
// This may cause reallocating the internal buffer to make room for '\0'. It may
// therefore invalidate earlier return values of cbuf_resize() and cbuf_modify()
const char* cbuf_getz(char_buffer* buf)
{
    if (buf->len == 0) {
        return "";
    } else {
        cbuf_reserve_one_more(buf);
        buf->str[buf->len] = '\0';
        return buf->str;
    }
}


// Get as block
char_range cbuf_getr(const char_buffer* buf)
{
    return range_n(buf->str, buf->len);
}


// Set string length. If length is thereby increased, the
// added characters are not initialized - they are garbage.
// Result is the same as cbuf_modify()
char* cbuf_resize(char_buffer* buf, size_t len)
{
    cbuf_reserve_total(buf, len);
    buf->len = len;
    return buf->str;
}


// Get modifyable string data
// If the string length is 0, NULL may be returned.
char* cbuf_modify(char_buffer* buf)
{
    return buf->str;
}


// Empty the buffer but keep the memory
void cbuf_clear(char_buffer* buf)
{
    buf->len = 0;
}


// Append character
void cbuf_putc(char_buffer* buf, char ch)
{
    cbuf_reserve_one_more(buf);
    buf->str[buf->len++] = ch;
}


// Append nul-terminated string
void cbuf_putz(char_buffer* buf, const char* str)
{
    cbuf_putn(buf, str, strlen(str));
}


// Append character block
void cbuf_putn(char_buffer* buf, const char* str, size_t len)
{
    if (len) {
        cbuf_reserve_more(buf, len);
        memcpy(buf->str + buf->len, str, len);
        buf->len += len;
    }
}


// Append character block
void cbuf_putr(char_buffer* buf, char_range range)
{
    cbuf_putn(buf, range.str, range.len);
}


// Implements the output stream made by cbuf_ostream()
static void put_in_buffer(void* user, char ch)
{
    cbuf_putc((char_buffer*)user, ch);
}


// Make 'out' an output stream appending to 'buf'
void cbuf_ostream(ostream* out, char_buffer* buf)
{
    out->put  = put_in_buffer;
    out->user = buf;
}


// Read entire file into memory in text mode
void cbuf_load_text(char_buffer* buf, const char* path)
{
    io_file file;
    io_open(&file, path, io_read_bin);
    io_seek_end(&file);
    size_t size = io_tell(&file);
    void*  data = cbuf_resize(buf, size);
    io_reopen(&file, io_read_text);
    size = io_read(&file, data, size);
    cbuf_resize(buf, size);
    io_close(&file);
}


// Read entire file into memory in binary mode
void cbuf_load_bin(char_buffer* buf, const char* path)
{
    io_file file;
    io_open(&file, path, io_read_bin);
    io_seek_end(&file);
    size_t size = io_tell(&file);
    void*  data = cbuf_resize(buf, size);
    io_seek_begin(&file);
    io_read_exact(&file, data, size);
    io_close(&file);
}
