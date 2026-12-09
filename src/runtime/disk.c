#include <runtime/alloc.h>
#include <runtime/char.h>
#include <runtime/chars.h>
#include <runtime/disk.h>
#include <runtime/drive.h>
#include <runtime/filespec.h>
#include <runtime/init.h>
#include <runtime/istream.h>
#include <runtime/memory.h>
#include <runtime/ostream.h>
#include <runtime/types.h>
#include <runtime/unicode.h>
#include <runtime/utf8.h>
#include <runtime/util.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


// What a channel has not read ahead yet
#define DISK_NONE   (-3)

// What GET# gives after the end of a file, as a 1541 does
#define DISK_AFTER_END  199

// The bits of ST
#define ST_TIMEOUT_READ 2
#define ST_END          64


typedef struct disk_channel disk_channel;


// A channel, a secondary address of a device
struct disk_channel {
    disk_device*    device;
    int             sa;
    bool            open;
    drive_file*     file;       // NULL if OPEN found no file: it reads as
                                // after its end
    uint32_t*       listing;    // The directory, "$", as characters, if it
    size_t          listing_len;    // was opened; then 'file' is NULL
    size_t          listing_pos;
    bool            writing;
    bool            at_end;     // The last character has been read
    int32_t         next;       // The character read ahead, or DISK_NONE
    unsigned char   bytes[UTF8_MAX_UNITS];  // The bytes of the character
    int             bytes_len;              // being read, in UTF-8, not yet
    int             bytes_pos;              // given to the istream
    bool            bytes_last;             // It is the last of the file
    char            utf8[UTF8_MAX_UNITS];   // A character being written,
    int             utf8_len;               // in UTF-8, until it is whole
    int             utf8_need;
    uint32_t        not_byte;   // A character too large for a file of bytes
    ostream         out;
    istream         in;
};


// A device with a disk
struct disk_device {
    drive*          disk;
    disk_channel    channels[16];
    int             code;       // The message of the error channel: its code,
    int             track;      // and its track and sector
    int             sector;
    char            message[48];    // The message as it is read, ending in CR
    size_t          message_len;    // 0 until it is read
    size_t          message_pos;
    char*           command;    // A command being written to channel 15
    size_t          command_len;
    size_t          command_cap;
};


// The device 'device', which has a disk
static disk_device* disk_device_of(int device)
{
    return runtime.disks.devices[device - DISK_FIRST];
}


// Set the message of the error channel
static void disk_message(disk_device* dev, int code, int track, int sector)
{
    dev->code = code;
    dev->track = track;
    dev->sector = sector;
    dev->message_len = 0;
    dev->message_pos = 0;
}


// The text of 'code' in the error channel, as a 1541 writes it
static const char* disk_text(int code)
{
    switch (code) {
        case DOS_OK:                return " OK";
        case DOS_SCRATCHED:         return " FILES SCRATCHED";
        case DOS_READ_ERROR:        return "READ ERROR";
        case DOS_WRITE_ERROR:       return "WRITE ERROR";
        case DOS_WRITE_PROTECT:     return "WRITE PROTECT ON";
        case DOS_WRITE_FILE_OPEN:   return "WRITE FILE OPEN";
        case DOS_FILE_NOT_OPEN:     return "FILE NOT OPEN";
        case DOS_NOT_FOUND:         return "FILE NOT FOUND";
        case DOS_EXISTS:            return "FILE EXISTS";
        case DOS_TYPE_MISMATCH:     return "FILE TYPE MISMATCH";
        case DOS_DISK_FULL:         return "DISK FULL";
        case DOS_VERSION:           return "CBM DOS V2.6 1541";
        case DOS_NOT_READY:         return "DRIVE NOT READY";
        default:                    return code >= 30 && code <= 34 ? "SYNTAX ERROR" : "ERROR";
    }
}


// Close the file of a channel, if any, with the error of closing it in the
// error channel
static void disk_close_channel(disk_channel* ch)
{
    if (ch->file) {
        int code = ch->device->disk->ops->close(ch->file);
        if (code != DOS_OK) {
            disk_message(ch->device, code, 0, 0);
        }
    }
    xfree(ch->listing);
    ch->listing = NULL;
    ch->file = NULL;
    ch->open = false;
    ch->writing = false;
}


RT_STATIC void disk_close_all(void)
{
    for (size_t d = 0; d < DISK_DEVICES; ++d) {
        disk_device* dev = runtime.disks.devices[d];
        for (size_t sa = 0; dev && sa < 16; ++sa) {
            disk_close_channel(&dev->channels[sa]);
        }
    }
}


static void disk_at_exit(void)
{
    disk_close_all();
}


//-----------------------------------------------------------------------------
//  Writing: PRINT# and CMD
//-----------------------------------------------------------------------------

static void disk_run(disk_device* dev, char_range command);


// Write the character 'code' to the file of a channel
static void disk_write(disk_channel* ch, uint32_t code)
{
    if (!ch->file || !ch->writing) {
        return;
    }
    int result = ch->device->disk->ops->write(ch->file, code);
    if (result == DOS_NOT_BYTE) {
        if (!ch->not_byte) {
            ch->not_byte = code;
        }
    } else if (result != DOS_OK) {
        disk_message(ch->device, result, 0, 0);
    }
}


// The ostream of a channel: bytes of UTF-8 become characters for the file,
// or a command for channel 15, which runs at its CR
static void disk_put(void* user, char byte)
{
    disk_channel* ch = (disk_channel*)user;
    disk_device* dev = ch->device;
    if (ch->sa == 15) {
        if (byte == '\r') {
            disk_run(dev, range_n(dev->command, dev->command_len));
            dev->command_len = 0;
            return;
        }
        if (dev->command_len == dev->command_cap) {
            dev->command_cap = dev->command_cap < 64 ? 64 : dev->command_cap * 2;
            dev->command = (char*)xrealloc(dev->command, dev->command_cap);
        }
        dev->command[dev->command_len++] = byte;
        return;
    }
    unsigned char b = (unsigned char)byte;
    if (ch->utf8_len == 0) {
        if (b < 0x80u) {
            disk_write(ch, b);
            return;
        }
        ch->utf8_need = (b & 0xE0u) == 0xC0u ? 2 : (b & 0xF0u) == 0xE0u ? 3
                      : (b & 0xF8u) == 0xF0u ? 4 : 1;
    }
    ch->utf8[ch->utf8_len++] = byte;
    if (ch->utf8_len < ch->utf8_need) {
        return;
    }
    codepoint code;
    if (utf8_decode(&code, ch->utf8, (size_t)ch->utf8_len) != (size_t)ch->utf8_len) {
        code = (unsigned char)ch->utf8[0];
    }
    ch->utf8_len = 0;
    disk_write(ch, (uint32_t)code);
}


//-----------------------------------------------------------------------------
//  Reading: INPUT# and GET#
//-----------------------------------------------------------------------------

// The next character of a channel's file, DRIVE_END at its end; a read
// error is in the error channel and ends it
static int32_t disk_read(disk_channel* ch)
{
    if (ch->listing) {
        return ch->listing_pos < ch->listing_len ? (int32_t)ch->listing[ch->listing_pos++]
                                                 : DRIVE_END;
    }
    if (!ch->file || ch->writing) {
        return DRIVE_END;
    }
    int32_t code = ch->device->disk->ops->read(ch->file);
    if (code < DRIVE_END) {
        disk_message(ch->device, -code, 0, 0);
        code = DRIVE_END;
    }
    return code;
}


// Make 'code' the character being given to the istream
static void disk_take(disk_channel* ch, int32_t code, bool last)
{
    char bytes[UTF8_MAX_UNITS];
    ch->bytes_len = (int)utf8_encode(bytes, (codepoint)code);
    memcpy(ch->bytes, bytes, (size_t)ch->bytes_len);
    ch->bytes_pos = 0;
    ch->bytes_last = last;
}


// The istream of channel 15: the message of the error channel, ending in
// CR, with ST 64; after it has been read, it is "00, OK,00,00"
static int disk_get_message(disk_device* dev)
{
    if (dev->message_len == 0) {
        int len = snprintf(dev->message, sizeof(dev->message), "%02d,%s,%02d,%02d\r",
                           dev->code, disk_text(dev->code), dev->track, dev->sector);
        dev->message_len = (size_t)len;
        dev->message_pos = 0;
    }
    int byte = (unsigned char)dev->message[dev->message_pos++];
    runtime.memory.ram[MEMORY_ST] = 0;
    if (dev->message_pos == dev->message_len) {
        runtime.memory.ram[MEMORY_ST] = ST_END;
        disk_message(dev, DOS_OK, 0, 0);
    }
    return byte;
}


// The istream of a data channel: the characters of the file in UTF-8. ST is
// 64 with the last byte of the last character; after it, GET# gets
// CHR$(199) with ST 66, as on a 1541, and INPUT# the end
static int disk_get(void* user, istream_how how)
{
    disk_channel* ch = (disk_channel*)user;
    if (ch->sa == 15) {
        return disk_get_message(ch->device);
    }
    if (ch->bytes_pos == ch->bytes_len) {
        if (!ch->at_end) {
            int32_t code = ch->next != DISK_NONE ? ch->next : disk_read(ch);
            if (code == DRIVE_END) {
                ch->at_end = true;
            } else {
                ch->next = disk_read(ch);
                disk_take(ch, code, ch->next == DRIVE_END);
            }
        }
        if (ch->at_end) {
            if (how == istream_line) {
                runtime.memory.ram[MEMORY_ST] |= ST_END;
                return ISTREAM_END;
            }
            disk_take(ch, DISK_AFTER_END, false);
        }
    }
    int byte = ch->bytes[ch->bytes_pos++];
    if (ch->at_end) {
        runtime.memory.ram[MEMORY_ST] = ST_END | ST_TIMEOUT_READ;
    } else if (ch->bytes_pos == ch->bytes_len && ch->bytes_last) {
        ch->at_end = true;
        runtime.memory.ram[MEMORY_ST] = ST_END;
    } else {
        runtime.memory.ram[MEMORY_ST] = 0;
    }
    return byte;
}


//-----------------------------------------------------------------------------
//  Commands
//-----------------------------------------------------------------------------

static bool disk_matches(char_range pattern, const char* name);


// Whether 'spec' is a CBM name with a wildcard, "?" or "*", which only
// reading and scratching take. In a native path they are characters
static bool disk_wild(const file_spec* spec)
{
    return spec->kind == fspec_cbm && (memchr(spec->name.str, '*', spec->name.len)
                                       || memchr(spec->name.str, '?', spec->name.len));
}


// 'entry' of the directory as the name of a file in '*spec', of the type
// 'type', for a file that a pattern matched; false if it cannot be one
static bool disk_entry_spec(const drive_entry* entry, char type, file_spec* spec)
{
    if (fspec_parse_disk(spec, range_z(entry->name)) != fspec_ok || spec->replace
        || spec->type || spec->mode) {
        return false;
    }
    spec->type = type;
    return true;
}


// Parse 'name' from a command; false and "33,SYNTAX ERROR" if it cannot be,
// or "30,SYNTAX ERROR" if it has a wildcard where 'wild' is false, as a 1541
// gives
static bool disk_name(disk_device* dev, char_range name, file_spec* spec, bool wild)
{
    if (fspec_parse_disk(spec, name) != fspec_ok || spec->replace) {
        disk_message(dev, DOS_SYNTAX_NAME, 0, 0);
        return false;
    }
    if (!wild && disk_wild(spec)) {
        disk_message(dev, DOS_SYNTAX_PATTERN, 0, 0);
        return false;
    }
    return true;
}


// The part of 'command' after its ':', or 'none' if it has none
static bool disk_after_colon(char_range command, char_range* rest)
{
    const char* colon = (const char*)memchr(command.str, ':', command.len);
    if (!colon) {
        return false;
    }
    *rest = range_n(colon + 1, command.len - (size_t)(colon + 1 - command.str));
    return true;
}


// The part of 'text' up to 'sep', taken from it with 'sep'
static char_range disk_split(char_range* text, char sep)
{
    const char* at = (const char*)memchr(text->str, sep, text->len);
    size_t len = at ? (size_t)(at - text->str) : text->len;
    char_range part = range_n(text->str, len);
    size_t skip = at ? len + 1 : len;
    text->str += skip;
    text->len -= skip;
    return part;
}


// Scratch the files a pattern in 'spec' matches, adding their number to
// '*total'. Gives a code of the 1541
static int disk_scratch_matches(disk_device* dev, const file_spec* spec, size_t* total)
{
    drive_directory dir;
    int code = dev->disk->ops->directory(dev->disk, &dir);
    for (size_t i = 0; code == DOS_OK && i < dir.count; ++i) {
        file_spec one;
        if (disk_matches(spec->name, dir.entries[i].name)
            && disk_entry_spec(&dir.entries[i], spec->type, &one)) {
            size_t count = 0;
            code = dev->disk->ops->scratch(dev->disk, &one, &count);
            *total += count;
        }
    }
    drive_directory_free(&dir);
    return code;
}


// S0:NAME[,NAME...]: "01, FILES SCRATCHED,nn,00" with the number scratched.
// A name may be a pattern, which scratches every file it matches
static void disk_scratch(disk_device* dev, char_range names)
{
    size_t total = 0;
    while (names.len > 0) {
        file_spec spec;
        if (!disk_name(dev, disk_split(&names, ','), &spec, true)) {
            return;
        }
        size_t count = 0;
        int code = disk_wild(&spec) ? disk_scratch_matches(dev, &spec, &count)
                                    : dev->disk->ops->scratch(dev->disk, &spec, &count);
        total += count;
        if (code != DOS_OK) {
            disk_message(dev, code, 0, 0);
            return;
        }
    }
    disk_message(dev, DOS_SCRATCHED, (int)total, 0);
}


// R0:NEW=OLD
static void disk_rename(disk_device* dev, char_range names)
{
    file_spec new_name;
    file_spec old;
    char_range first = disk_split(&names, '=');
    if (!disk_name(dev, first, &new_name, false) || !disk_name(dev, names, &old, false)) {
        return;
    }
    disk_message(dev, dev->disk->ops->rename(dev->disk, &new_name, &old), 0, 0);
}


// C0:NEW=OLD[,OLD...]: a new file with the characters of the old ones after
// each other, of the type of the first
static void disk_copy(disk_device* dev, char_range names)
{
    drive* disk = dev->disk;
    file_spec new_name;
    if (!disk_name(dev, disk_split(&names, '='), &new_name, false)) {
        return;
    }
    drive_file* to = NULL;
    int code = DOS_OK;
    while (names.len > 0 && code == DOS_OK) {
        file_spec old;
        if (!disk_name(dev, disk_split(&names, ','), &old, false)) {
            code = -1;
            break;
        }
        drive_file* from;
        code = disk->ops->open(disk, &old, old.type, 'R', false, &from);
        if (code != DOS_OK) {
            break;
        }
        if (!to) {
            code = disk->ops->open(disk, &new_name, from->type, 'W', false, &to);
        }
        for (int32_t ch = code == DOS_OK ? disk->ops->read(from) : DRIVE_END;
             ch >= 0 && code == DOS_OK; ch = disk->ops->read(from)) {
            code = disk->ops->write(to, (uint32_t)ch);
        }
        disk->ops->close(from);
    }
    if (to) {
        int closed = disk->ops->close(to);
        code = code == DOS_OK ? closed : code;
    }
    if (code >= 0) {
        disk_message(dev, code == DOS_NOT_BYTE ? DOS_WRITE_ERROR : code, 0, 0);
    }
}


// Run a command of the 1541, as written to channel 15: S, R, C, I, V, UI and
// UJ. Any other, N among them, is "31,SYNTAX ERROR"
static void disk_run(disk_device* dev, char_range command)
{
    if (command.len == 0) {
        return;
    }
    char letter = to_upper(command.str[0]);
    char second = command.len > 1 ? to_upper(command.str[1]) : '\0';
    char_range rest;
    if (letter == 'I' || letter == 'V') {
        disk_message(dev, DOS_OK, 0, 0);
    } else if (letter == 'U' && (second == 'I' || second == 'J' || second == ':'
                                 || second == '9')) {
        disk_message(dev, DOS_VERSION, 0, 0);
    } else if (letter == 'S' && disk_after_colon(command, &rest)) {
        disk_scratch(dev, rest);
    } else if (letter == 'R' && disk_after_colon(command, &rest)) {
        disk_rename(dev, rest);
    } else if (letter == 'C' && disk_after_colon(command, &rest)) {
        disk_copy(dev, rest);
    } else {
        disk_message(dev, DOS_SYNTAX_COMMAND, 0, 0);
    }
}


//-----------------------------------------------------------------------------
//  The directory: "$"
//-----------------------------------------------------------------------------

// The directory as characters, being built
typedef struct {
    uint32_t*   chars;
    size_t      len;
    size_t      cap;
} disk_listing;


static void disk_list_put(disk_listing* list, uint32_t ch)
{
    if (list->len == list->cap) {
        list->cap = list->cap < 256 ? 256 : list->cap * 2;
        list->chars = (uint32_t*)xrealloc(list->chars, alloc_mul(list->cap, sizeof(uint32_t)));
    }
    list->chars[list->len++] = ch;
}


// Put the characters of 'text' in UTF-8, at most 'max' of them; gives how
// many were put
static size_t disk_list_text(disk_listing* list, const char* text, size_t max)
{
    size_t count = 0;
    size_t len = strlen(text);
    while (len > 0 && count < max) {
        codepoint code;
        size_t used = utf8_decode_lenient(&code, text, len);
        disk_list_put(list, (uint32_t)code);
        text += used;
        len -= used;
        ++count;
    }
    return count;
}


// Put 'count' spaces
static void disk_list_spaces(disk_listing* list, size_t count)
{
    while (count-- > 0) {
        disk_list_put(list, ' ');
    }
}


// The start of a line: its link, which BASIC sets again when it loads the
// directory, so a 1541 gives 1, 1, and its number
static void disk_list_line(disk_listing* list, uint64_t number)
{
    if (number > 65535u) {
        number = 65535u;
    }
    disk_list_put(list, 1);
    disk_list_put(list, 1);
    disk_list_put(list, (uint32_t)(number & 255u));
    disk_list_put(list, (uint32_t)(number >> 8));
}


// The line of 'entry', 32 characters with the 0 at its end, as a 1541
// gives it, longer only for a name of more than 16 characters: the blocks
// as the line number; spaces, so the names begin in the same column; the
// name in quotes, padded to 16; " " or "*" for a file being written; the
// type; and " " or "<" for a locked file
static void disk_list_entry(disk_listing* list, const drive_entry* entry)
{
    disk_list_line(list, entry->blocks);
    size_t lead = entry->blocks < 10 ? 3 : entry->blocks < 100 ? 2 : 1;
    disk_list_spaces(list, lead);
    disk_list_put(list, '"');
    size_t len = disk_list_text(list, entry->name, SIZE_MAX);
    disk_list_put(list, '"');
    if (len < 16) {
        disk_list_spaces(list, 16 - len);
    }
    disk_list_put(list, entry->open ? '*' : ' ');
    const char* type = entry->type == 'P' ? "PRG" : entry->type == 'U' ? "USR"
                     : entry->type == 'L' ? "REL" : entry->type == 'D' ? "DEL" : "SEQ";
    disk_list_text(list, type, 3);
    disk_list_put(list, entry->locked ? '<' : ' ');
    size_t used = lead + 1 + (len < 16 ? 16 : len) + 1 + 5;
    if (used < 27) {
        disk_list_spaces(list, 27 - used);
    }
    disk_list_put(list, 0);
}


// Whether 'name' matches 'pattern', in UTF-8, as on a 1541: "?" is any
// character, and "*" the rest of the name, whatever follows it
static bool disk_matches(char_range pattern, const char* name)
{
    size_t len = strlen(name);
    while (pattern.len > 0) {
        codepoint want;
        size_t used = utf8_decode_lenient(&want, pattern.str, pattern.len);
        if (want == '*') {
            return true;
        }
        if (len == 0) {
            return false;
        }
        codepoint got;
        size_t took = utf8_decode_lenient(&got, name, len);
        if (want != '?' && want != got) {
            return false;
        }
        pattern.str += used;
        pattern.len -= used;
        name += took;
        len -= took;
    }
    return len == 0;
}


// Whether 'entry' is to be listed for the patterns 'patterns', separated by
// ",", and 'type', '\0' for any
static bool disk_listed(const drive_entry* entry, char_range patterns, char type)
{
    if (type && entry->type != type) {
        return false;
    }
    bool any = false;
    while (patterns.len > 0) {
        char_range pattern = disk_split(&patterns, ',');
        if (pattern.len == 0) {
            continue;
        }
        any = true;
        if (disk_matches(pattern, entry->name)) {
            return true;
        }
    }
    return !any;
}


// Open the directory, "$[drive][:pattern[,pattern...]][=type]", on channel
// 'sa': as a 1541 does with the secondary address 0, the directory as a
// BASIC program, which loads at $0401. With any other secondary address, a
// 1541 gives the blocks of the directory as they are on the disk, which a
// native directory does not have, so that is "33,SYNTAX ERROR", as REL
// files are
static void disk_open_directory(disk_device* dev, disk_channel* ch, char_range name)
{
    if (ch->sa != 0) {
        disk_message(dev, DOS_SYNTAX_NAME, 0, 0);
        return;
    }
    char_range rest = range_n(name.str + 1, name.len - 1);
    char type = '\0';
    const char* equals = (const char*)memchr(rest.str, '=', rest.len);
    if (equals) {
        char letter = equals + 1 < rest.str + rest.len ? to_upper(equals[1]) : '\0';
        type = letter == 'R' ? 'L' : strchr("PSU", letter) && letter ? letter : '\0';
        rest.len = (size_t)(equals - rest.str);
    }
    char_range patterns = range_n("", 0);
    disk_after_colon(rest, &patterns);
    for (size_t i = 0; i < rest.len && is_digit(rest.str[i]); ++i) {
        if (rest.str[i] != '0') {
            disk_message(dev, DOS_NOT_READY, 0, 0);     // A 1541 has drive 0 only
            return;
        }
    }
    drive_directory dir;
    int code = dev->disk->ops->directory(dev->disk, &dir);
    disk_message(dev, code, 0, 0);
    if (code != DOS_OK) {
        return;
    }
    disk_listing list = { NULL, 0, 0 };
    disk_list_put(&list, 0x01);         // The address it loads at, $0401
    disk_list_put(&list, 0x04);
    disk_list_line(&list, 0);
    disk_list_put(&list, 0x12);         // {RVON}
    disk_list_put(&list, '"');
    size_t len = disk_list_text(&list, dir.name, 16);
    disk_list_spaces(&list, 16 - len);
    disk_list_put(&list, '"');
    disk_list_put(&list, ' ');
    disk_list_text(&list, dir.id, 5);
    disk_list_put(&list, 0);
    for (size_t i = 0; i < dir.count; ++i) {
        if (disk_listed(&dir.entries[i], patterns, type)) {
            disk_list_entry(&list, &dir.entries[i]);
        }
    }
    disk_list_line(&list, dir.free);
    disk_list_text(&list, "BLOCKS FREE.", 12);
    disk_list_spaces(&list, 13);
    disk_list_put(&list, 0);
    disk_list_put(&list, 0);
    disk_list_put(&list, 0);
    drive_directory_free(&dir);
    ch->listing = list.chars;
    ch->listing_len = list.len;
    ch->listing_pos = 0;
}


//-----------------------------------------------------------------------------
//  Devices and channels
//-----------------------------------------------------------------------------

RT_STATIC void disk_attach(int device, drive* disk)
{
    disk_device* dev = (disk_device*)xmalloc(sizeof(disk_device));
    dev->disk = disk;
    dev->command = NULL;
    dev->command_len = 0;
    dev->command_cap = 0;
    for (int sa = 0; sa < 16; ++sa) {
        disk_channel* ch = &dev->channels[sa];
        ch->device = dev;
        ch->sa = sa;
        ch->open = false;
        ch->file = NULL;
        ch->listing = NULL;
        ch->writing = false;
    }
    disk_message(dev, DOS_VERSION, 0, 0);
    runtime.disks.devices[device - DISK_FIRST] = dev;
    if (!runtime.disks.hooked) {
        atexit(disk_at_exit);
        runtime.disks.hooked = true;
    }
}


RT_STATIC bool disk_present(int device)
{
    return device >= DISK_FIRST && device < DISK_FIRST + DISK_DEVICES
        && disk_device_of(device) != NULL;
}


// Set up a channel that is opened
static void disk_reset_channel(disk_channel* ch)
{
    ch->open = true;
    ch->file = NULL;
    ch->listing = NULL;
    ch->writing = false;
    ch->at_end = false;
    ch->next = DISK_NONE;
    ch->bytes_len = 0;
    ch->bytes_pos = 0;
    ch->bytes_last = false;
    ch->utf8_len = 0;
    ch->not_byte = 0;
    ostream_init(&ch->out, disk_put, ch);
    ch->out.newline = '\r';
    istream_init(&ch->in, disk_get, ch);
}


// Open 'name' on channel 'sa' of 'dev', not 15, of 'type' and in 'mode', as
// the name says if '\0'
static void disk_open_file(disk_device* dev, int sa, char_range name, char type, char mode);


RT_STATIC void disk_open(int device, int sa, char_range name)
{
    disk_device* dev = disk_device_of(device);
    runtime.memory.ram[MEMORY_ST] = 0;
    if (sa == 15) {
        disk_reset_channel(&dev->channels[sa]);
        disk_run(dev, name);
        return;
    }
    char type = '\0';
    char mode = '\0';
    if (sa == 0 || sa == 1) {
        mode = sa == 1 ? 'W' : 'R';
        type = 'P';
    }
    disk_open_file(dev, sa, name, type, mode);
}


RT_STATIC bool disk_is_prg(char_range name)
{
    file_spec spec;
    if (fspec_parse_disk(&spec, name) != fspec_ok || spec.kind == fspec_cbm || spec.type == 'P') {
        return true;
    }
    char_range path = spec.name;
    return path.len >= 4 && iequals_rz(range_n(path.str + path.len - 4, 4), ".prg");
}


RT_STATIC bool disk_open_program(int device, bool save, char_range name)
{
    disk_device* dev = disk_device_of(device);
    runtime.memory.ram[MEMORY_ST] = 0;
    disk_open_file(dev, save ? 1 : 0, name, disk_is_prg(name) ? 'P' : 'S', save ? 'W' : 'R');
    return dev->code == DOS_OK;
}


RT_STATIC bool disk_open_load(int device, char_range name)
{
    disk_device* dev = disk_device_of(device);
    runtime.memory.ram[MEMORY_ST] = 0;
    disk_open_file(dev, 0, name, 'P', 'R');
    return dev->code == DOS_OK;
}


RT_STATIC bool disk_open_save(int device, char_range name)
{
    disk_device* dev = disk_device_of(device);
    runtime.memory.ram[MEMORY_ST] = 0;
    disk_open_file(dev, 1, name, 'P', 'W');
    return dev->code == DOS_OK;
}


// Open in 'mode' the first file in the directory that the pattern in 'spec'
// matches, as a 1541 does, in '*file': to read it, to append to it, or to
// replace it with "@". Gives a code of the 1541: if none matches, "62,FILE
// NOT FOUND", or "64,FILE TYPE MISMATCH" for "@", as a 1541 says
static int disk_open_match(disk_device* dev, const file_spec* spec, char type, char mode,
                           drive_file** file)
{
    drive_directory dir;
    int code = dev->disk->ops->directory(dev->disk, &dir);
    if (code != DOS_OK) {
        return code;
    }
    code = mode == 'W' ? DOS_TYPE_MISMATCH : DOS_NOT_FOUND;
    for (size_t i = 0; i < dir.count; ++i) {
        file_spec one;
        if (disk_matches(spec->name, dir.entries[i].name)
            && disk_entry_spec(&dir.entries[i], spec->type, &one)) {
            code = dev->disk->ops->open(dev->disk, &one, type, mode, spec->replace, file);
            break;
        }
    }
    drive_directory_free(&dir);
    return code;
}


static void disk_open_file(disk_device* dev, int sa, char_range name, char type, char mode)
{
    disk_channel* ch = &dev->channels[sa];
    disk_close_channel(ch);
    disk_reset_channel(ch);
    if (name.len > 0 && name.str[0] == '$') {
        disk_open_directory(dev, ch, name);
        return;
    }
    file_spec spec;
    fspec_result parsed = fspec_parse_disk(&spec, name);
    if (parsed != fspec_ok) {
        disk_message(dev, parsed == fspec_empty ? 34 : DOS_SYNTAX_NAME, 0, 0);
        return;
    }
    if (!mode) {
        mode = spec.mode == 'M' || spec.mode == '\0' ? 'R' : spec.mode;
    }
    if (!type) {
        type = spec.type;
    }
    if (type == 'L') {
        disk_message(dev, DOS_SYNTAX_NAME, 0, 0);      // REL files are not supported
        return;
    }
    if (mode != 'R' && !type) {
        type = 'S';
    }
    drive_file* file;
    int code;
    if (!disk_wild(&spec)) {
        code = dev->disk->ops->open(dev->disk, &spec, type, mode, spec.replace, &file);
    } else if (mode == 'W' && !spec.replace) {
        code = DOS_SYNTAX_NAME;                         // A new file's name is no pattern
    } else {
        code = disk_open_match(dev, &spec, type, mode, &file);
    }
    disk_message(dev, code, 0, 0);
    if (code == DOS_OK) {
        ch->file = file;
        ch->writing = mode != 'R';
    }
}


RT_STATIC void disk_close(int device, int sa)
{
    disk_device* dev = disk_device_of(device);
    disk_channel* ch = &dev->channels[sa];
    if (sa != 15) {
        disk_close_channel(ch);
        return;
    }
    if (dev->command_len > 0) {
        disk_run(dev, range_n(dev->command, dev->command_len));
        dev->command_len = 0;
    }
    for (int i = 0; i < 16; ++i) {
        disk_close_channel(&dev->channels[i]);
    }
}


RT_STATIC ostream* disk_output(int device, int sa)
{
    return &disk_device_of(device)->channels[sa].out;
}


RT_STATIC istream* disk_input(int device, int sa)
{
    return &disk_device_of(device)->channels[sa].in;
}


RT_STATIC uint32_t disk_not_byte(int device, int sa)
{
    disk_channel* ch = &disk_device_of(device)->channels[sa];
    uint32_t code = ch->not_byte;
    ch->not_byte = 0;
    return code;
}
