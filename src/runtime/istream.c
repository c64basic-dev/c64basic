#include <runtime/istream.h>
#include <runtime/types.h>
#include <runtime/util.h>
#include <stdio.h>


RT_STATIC void istream_init(istream* in, get_fn* get, void* user)
{
    in->get   = get;
    in->user  = user;
    in->ahead = ISTREAM_NONE;
    in->keyboard = false;
}


// Reads a FILE* as a generic input device
static int getc_from_file(void* user, istream_how how)
{
    unused(how);
    int ch = fgetc((FILE*)user);
    return ch == EOF ? ISTREAM_END : ch;
}


RT_STATIC void istream_file(istream* in, FILE* file)
{
    istream_init(in, getc_from_file, file);
    in->keyboard = true;
}


RT_STATIC int istream_get(istream* in, istream_how how)
{
    if (in->ahead != ISTREAM_NONE) {
        int ch = in->ahead;
        in->ahead = ISTREAM_NONE;
        return ch;
    }
    return in->get(in->user, how);
}


RT_STATIC int istream_peek(istream* in, istream_how how)
{
    if (in->ahead == ISTREAM_NONE) {
        in->ahead = in->get(in->user, how);
    }
    return in->ahead;
}
