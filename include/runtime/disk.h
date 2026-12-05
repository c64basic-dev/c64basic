#ifndef RUNTIME_DISK_H
#define RUNTIME_DISK_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include <stdbool.h>
#include <stdint.h>
#include "chars.h"
#include "drive.h"
#include "istream.h"
#include "ostream.h"
#include "types.h"
#include "util.h"


// The C64 layer of disk drives, devices 8 to 15, as described in etc/disk.txt:
// what a BASIC program sees of a 1541. A device has 16 channels, its
// secondary addresses: 0 and 1 for LOAD and SAVE, 2 to 14 for data, and 15
// for commands and the error channel. Errors on the disk are silent, as on
// the C64: they are only in the error channel. ST, at address 144 of the
// memory, is 0 after OPEN, 64 with the last character of a file, and 66
// with CHR$(199) after its end


// The first device, and how many there are
#define DISK_FIRST      8
#define DISK_DEVICES    8


typedef struct disk_device disk_device;


// The disks, in runtime_globals
typedef struct {
    disk_device*    devices[DISK_DEVICES];  // NULL for a device without a disk
    bool            hooked;     // atexit() closes all files
} disk_state;


// Make 'disk' device 'device', which has no disk yet. The error channel
// says "73,CBM DOS V2.6 1541,00,00", as after a reset
RT_EXTERN void disk_attach(int device, drive* disk);


// Whether device 'device' has a disk
RT_EXTERN bool disk_present(int device);


// OPEN of secondary address 'sa' of device 'device', with 'name', which may
// be empty. For the command channel, the name is a command; otherwise it is
// a file. Makes ST 0. A channel that is open already is closed first
RT_EXTERN void disk_open(int device, int sa, char_range name);


// CLOSE of a channel; nothing if it is not open. Closing the command channel
// closes every file of the device, as on the 1541
RT_EXTERN void disk_close(int device, int sa);


// Close every file of every disk, with all its data, as the program ends or
// CLR forgets its files
RT_EXTERN void disk_close_all(void);


// What PRINT# and CMD write to a channel through. A new line is CR
RT_EXTERN ostream* disk_output(int device, int sa);


// What INPUT# and GET# read a channel through
RT_EXTERN istream* disk_input(int device, int sa);


// A character above 255 that was written to a file of bytes on the channel
// since the last call, which is an error of the program; or 0 if none
RT_EXTERN uint32_t disk_not_byte(int device, int sa);


#endif // RUNTIME_DISK_H
