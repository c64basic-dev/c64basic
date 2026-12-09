#include <runtime/init.h>
#include <runtime/keyboard.h>
#include <runtime/memory.h>
#include <runtime/ostream.h>
#include <runtime/screen.h>
#include <runtime/util.h>
#include <stdbool.h>
#include <string.h>
#include "roms.h"


// The bank of an address, and where in it the address is
#define BANK_OF(address)    ((address) >> 12)
#define OFFSET_OF(address)  ((address) & (MEMORY_BANK_SIZE - 1u))


// The banks with something of their own
#define BANK_LOW        0       // $0000: the processor port and the screen
#define BANK_BASIC      10      // $A000: BASIC ROM, 8 KB
#define BANK_IO         13      // $D000: I/O or the character set ROM
#define BANK_KERNAL     14      // $E000: KERNAL ROM, 8 KB


// The bits of the processor port that choose what is seen
#define PORT_LORAM      1u      // BASIC ROM, with HIRAM
#define PORT_HIRAM      2u      // KERNAL ROM
#define PORT_CHAREN     4u      // I/O rather than the character set ROM


// The processor port as the C64 starts: bits 0 to 3 and 5 are outputs, and
// BASIC, KERNAL and I/O are seen
#define PORT_DIRECTION_START    0x2Fu
#define PORT_START              0x37u


// The colour memory, 1 KB at $D800, of which the screen uses 1000
#define COLOURS_SIZE    1024u


// A read of the I/O, $D000 to $DFFF: the registers of the screen that are
// there, the colour memory, and otherwise what was written
static unsigned memory_peek_io(unsigned address)
{
    if (address == MEMORY_BORDER || address == MEMORY_BACKGROUND) {
        return screen_peek_frame(address == MEMORY_BORDER);
    }
    if (address == MEMORY_CHARSET) {
        return screen_peek_charset();
    }
    return runtime.memory.io[OFFSET_OF(address)];
}


// A write to the I/O. The colour memory keeps four bits
static void memory_poke_io(unsigned address, unsigned value)
{
    unsigned colour = address - MEMORY_COLOURS;
    if (colour < COLOURS_SIZE) {
        if (colour < SCREEN_ROWS * SCREEN_COLUMNS) {
            screen_poke(&std_output, colour, true);
        }
        value &= 0x0Fu;
    } else if (address == MEMORY_BORDER || address == MEMORY_BACKGROUND) {
        screen_poke_frame(&std_output, address == MEMORY_BORDER, value);
    } else if (address == MEMORY_CHARSET) {
        screen_poke_charset(&std_output, value);
    }
    runtime.memory.io[OFFSET_OF(address)] = (unsigned char)value;
}


static void memory_map(void);


// A write to the first bank, which holds the processor port, which changes
// what is seen, the screen memory, the cursor, the colour of text, reverse
// and the keyboard buffer
static void memory_poke_low(unsigned address, unsigned value)
{
    if (address - MEMORY_SCREEN < SCREEN_ROWS * SCREEN_COLUMNS) {
        screen_poke(&std_output, address - MEMORY_SCREEN, false);
    }
    runtime.memory.ram[address] = (unsigned char)value;
    if (address <= MEMORY_PORT) {
        memory_map();
    } else if (address == MEMORY_CURSOR_ROW || address == MEMORY_CURSOR_COLUMN) {
        screen_cursor_poked(&std_output);
    } else if (address == MEMORY_KEYS) {
        keyboard_keys_poked();
    } else if (address == MEMORY_TEXT_COLOUR || address == MEMORY_REVERSE) {
        screen_style_poked(&std_output);
    }
}


// A bank of RAM, for reading and for writing
static void memory_ram(memory_peek_bank* peek, memory_poke_bank* poke, unsigned bank)
{
    peek->data = runtime.memory.ram + bank * MEMORY_BANK_SIZE;
    peek->peek = NULL;
    poke->data = runtime.memory.ram + bank * MEMORY_BANK_SIZE;
    poke->poke = NULL;
}


// Set up the banks for what the processor port chooses, as on the C64. A
// bit set as an input is read as 1, so it chooses as if set
static void memory_map(void)
{
    memory_state* mem = &runtime.memory;
    unsigned port = mem->ram[MEMORY_PORT] | (unsigned)~mem->ram[MEMORY_PORT_DIRECTION];
    for (unsigned bank = 0; bank < MEMORY_BANKS; ++bank) {
        memory_ram(&mem->peek_banks[bank], &mem->poke_banks[bank], bank);
    }
    mem->poke_banks[BANK_LOW].data = NULL;
    mem->poke_banks[BANK_LOW].poke = memory_poke_low;
    if ((port & PORT_LORAM) && (port & PORT_HIRAM)) {
        mem->peek_banks[BANK_BASIC].data = mem->basic;
        mem->peek_banks[BANK_BASIC + 1].data = mem->basic + MEMORY_BANK_SIZE;
    }
    if (port & PORT_HIRAM) {
        mem->peek_banks[BANK_KERNAL].data = mem->kernal;
        mem->peek_banks[BANK_KERNAL + 1].data = mem->kernal + MEMORY_BANK_SIZE;
    }
    if (port & (PORT_LORAM | PORT_HIRAM)) {
        if (port & PORT_CHAREN) {
            mem->peek_banks[BANK_IO].data = NULL;
            mem->peek_banks[BANK_IO].peek = memory_peek_io;
            mem->poke_banks[BANK_IO].data = NULL;
            mem->poke_banks[BANK_IO].poke = memory_poke_io;
        } else {
            mem->peek_banks[BANK_IO].data = mem->chargen;
        }
    }
}


RT_STATIC void memory_init(void)
{
    memory_state* mem = &runtime.memory;
    memset(mem->ram, 0, sizeof(mem->ram));
    memset(mem->io, 0, sizeof(mem->io));
    memset(mem->basic, MEMORY_BRK, sizeof(mem->basic));
    memset(mem->kernal, MEMORY_BRK, sizeof(mem->kernal));
    mem->chargen = chargen_rom_data;
    mem->ram[MEMORY_PORT_DIRECTION] = PORT_DIRECTION_START;
    mem->ram[MEMORY_PORT] = PORT_START;
    mem->ram[MEMORY_HELD] = 64;
    memory_map();
}


RT_STATIC void memory_roms(const unsigned char* basic, const unsigned char* kernal,
                           const unsigned char* chargen)
{
    memory_state* mem = &runtime.memory;
    memcpy(mem->basic, basic, sizeof(mem->basic));
    memcpy(mem->kernal, kernal, sizeof(mem->kernal));
    mem->chargen = chargen;
    memory_map();
}


// PERF: a function the compiler can inline; with a constant address, it
//       could also pick the bank itself
RT_STATIC void memory_poke(unsigned address, unsigned value)
{
    const memory_poke_bank* bank = &runtime.memory.poke_banks[BANK_OF(address)];
    if (bank->data) {
        bank->data[OFFSET_OF(address)] = (unsigned char)value;
    } else {
        bank->poke(address, value);
    }
}


RT_STATIC unsigned memory_peek(unsigned address)
{
    const memory_peek_bank* bank = &runtime.memory.peek_banks[BANK_OF(address)];
    return bank->data ? bank->data[OFFSET_OF(address)] : bank->peek(address);
}


RT_STATIC bool memory_rom_at(unsigned address)
{
    const unsigned char* data = runtime.memory.peek_banks[BANK_OF(address)].data;
    const memory_state* mem = &runtime.memory;
    return data == mem->basic || data == mem->basic + MEMORY_BANK_SIZE
        || data == mem->kernal || data == mem->kernal + MEMORY_BANK_SIZE;
}
