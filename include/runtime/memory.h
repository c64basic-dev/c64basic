#ifndef RUNTIME_MEMORY_H
#define RUNTIME_MEMORY_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "util.h"


// The memory of the C64, as POKE and PEEK see it, and later machine code:
// 64 KB of RAM, 20 KB of ROM and 4 KB of I/O in an address space of 64 KB,
// in 16 banks of 4 KB. For each bank, peek_banks says what a read sees and
// poke_banks where a write goes: straight into a block of memory, or to a
// function, where something more happens. As on the C64, the processor
// port at address 1 chooses what is seen (bits 0 to 2):
//
//   $A000-$BFFF    BASIC ROM, or RAM
//   $D000-$DFFF    I/O, the ROM of the character set, or RAM
//   $E000-$FFFF    KERNAL ROM, or RAM
//
// A write where there is ROM goes to the RAM below it. Some addresses do
// what they do on the C64:
//
//   0, 1           the processor port: its directions and its bits
//   144            ST, the status of I/O
//   198, 631-640   the keyboard buffer: the number of keys, and the keys
//   199            reverse, as {RVON} and {RVOF} set it
//   211, 214       the column and row of the cursor in screen mode
//   217-241        which rows start a logical line, in screen mode
//   646            the colour of text
//   1024-2023      the screen memory, a screen code for each character
//   53272          the character set: 21 upper case and graphics, 23 lower
//                  and upper case
//   53280, 53281   the border and the background colour
//   55296-56295    the colour memory, a colour for each character
//
// See doc/screen.txt


// The size of the keyboard buffer, as the C64 sets it at 649
#define MEMORY_KEY_BUFFER_SIZE  10


// The size of the memory, and of its banks
#define MEMORY_SIZE         65536
#define MEMORY_BANK_SIZE    4096
#define MEMORY_BANKS        16


// Addresses with a meaning of their own
#define MEMORY_PORT_DIRECTION   0
#define MEMORY_PORT             1
#define MEMORY_ST               144
#define MEMORY_HELD             197     // The key held down, 64 for none
#define MEMORY_KEYS             198     // The number of keys in the buffer
#define MEMORY_REVERSE          199     // 18 while {RVON} is in effect
#define MEMORY_CURSOR_COLUMN    211     // In the logical line, 0 to 79
#define MEMORY_CURSOR_ROW       214     // 0 to 24
#define MEMORY_LINE_LINKS       217     // For each row: bit 7 set if it
                                        // starts a logical line
#define MEMORY_KEY_BUFFER       631     // 10 keys typed, in PETSCII
#define MEMORY_TEXT_COLOUR      646
#define MEMORY_SCREEN           1024
#define MEMORY_CHARSET          53272
#define MEMORY_BORDER           53280
#define MEMORY_BACKGROUND       53281
#define MEMORY_COLOURS          55296


// What a bank does on a read: 'data' is its 4 KB, or NULL, and then 'peek'
// gives the byte at an address
typedef struct {
    const unsigned char* data;
    unsigned (*peek)(unsigned address);
} memory_peek_bank;


// What a bank does on a write: 'data' is its 4 KB, or NULL, and then 'poke'
// takes the byte at an address
typedef struct {
    unsigned char* data;
    void (*poke)(unsigned address, unsigned value);
} memory_poke_bank;


// The size of the ROMs of BASIC and the KERNAL, and BRK, the opcode they
// are filled with (doc/environment.txt)
#define MEMORY_ROM_SIZE     8192
#define MEMORY_BRK          0x00


// The state of the memory, in runtime_globals. The I/O is kept as bytes,
// of which the colour memory uses the low four bits. The ROMs of BASIC and
// the KERNAL are all BRK; the ROM of the character set is our own font
typedef struct {
    unsigned char    ram[MEMORY_SIZE];
    unsigned char    io[MEMORY_BANK_SIZE];
    unsigned char    basic[MEMORY_ROM_SIZE];
    unsigned char    kernal[MEMORY_ROM_SIZE];
    const unsigned char* chargen;   // 4 KB, our own font unless --roms
    memory_peek_bank peek_banks[MEMORY_BANKS];
    memory_poke_bank poke_banks[MEMORY_BANKS];
} memory_state;


// Set up the memory as the C64 starts: RAM empty, the ROMs and I/O seen,
// and BASIC and the KERNAL all BRK
RT_EXTERN void memory_init(void);


// The ROMs of the C64 instead of ours, as the option --roms of the
// compiler gives them: 'basic' and 'kernal' of MEMORY_ROM_SIZE bytes, and
// 'chargen' of 4 KB, which must stay
RT_EXTERN void memory_roms(const unsigned char* basic, const unsigned char* kernal,
                           const unsigned char* chargen);


// POKE: 'value', 0 to 255, at 'address', 0 to 65535
RT_EXTERN void memory_poke(unsigned address, unsigned value);


// PEEK: the byte at 'address', 0 to 65535
RT_EXTERN unsigned memory_peek(unsigned address);


// Whether a read of 'address' sees the ROM of BASIC or of the KERNAL, as
// the processor port chooses, not the RAM below it
RT_EXTERN bool memory_rom_at(unsigned address);


#endif // RUNTIME_MEMORY_H
