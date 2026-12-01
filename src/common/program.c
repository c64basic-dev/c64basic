#include <common/cbuffer.h>
#include <common/filename.h>
#include <common/init.h>
#include <common/io.h>
#include <common/message.h>
#include <common/petscii.h>
#include <common/program.h>
#include <runtime.h>
#include <stdbool.h>
#include <stddef.h>


// Read a BASIC program into 'buf'
bool program_load(char_buffer* buf, const file_spec* spec, char_range dir,
                  const char** path)
{
    io_file file;
    if (!fspec_open(&file, spec, dir)) {
        return false;
    }
    if (path) {
        *path = file.path;
    }

    // All of it is read before anything is done with it, so the file is
    // closed if that gives an error
    io_seek_end(&file);
    size_t size = io_tell(&file);
    io_seek_begin(&file);
    cbuf_clear(&common.program.contents);
    if (size) {
        io_read_exact(&file, cbuf_resize(&common.program.contents, size), size);
    }
    io_close(&file);

    const char* data = cbuf_getz(&common.program.contents);
    if (petscii_is_crunched(data, size)) {
        petscii_decrunch(buf, data, size, file.path);
    } else {
        path_parts parts;
        path_split(&parts, file.path);
        if (iequals_rz(path_extension(&parts), ".prg")) {
            msg_error("\"$Z\" is not a BASIC program saved on a Commodore 64",
                      file.path);
        }
        cbuf_putn(buf, data, size);
    }
    return true;
}
