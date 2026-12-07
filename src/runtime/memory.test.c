#include <runtime/init.h>
#include <runtime/memory.h>
#include <testing.h>
#include "roms.h"
#include "test_runtime.h"


// What the processor port shows as the C64 starts: BASIC, KERNAL and I/O,
// with RAM below the ROMs for writes. BASIC and the KERNAL are all BRK
static void test_memory_start(void)
{
    memory_init();
    TEST(memory_peek(0) == 0x2F && memory_peek(1) == 0x37);
    for (unsigned address = 0xA000; address <= 0xBFFF; ++address) {
        TEST(memory_peek(address) == MEMORY_BRK);
    }
    for (unsigned address = 0xE000; address <= 0xFFFF; ++address) {
        TEST(memory_peek(address) == MEMORY_BRK);
    }
    memory_poke(0xA000, 0x55);
    TEST(memory_peek(0xA000) == MEMORY_BRK);
    TEST(runtime.memory.ram[0xA000] == 0x55);
    memory_poke(0xC000, 0x66);
    TEST(memory_peek(0xC000) == 0x66);
    memory_poke(MEMORY_ST, 64);
    TEST(runtime.memory.ram[MEMORY_ST] == 64);
    memory_poke(MEMORY_ST, 0);
}


// The processor port chooses what is seen
static void test_memory_port(void)
{
    memory_init();
    memory_poke(0xA000, 0x55);
    memory_poke(0xE000, 0x77);
    memory_poke(1, 0x36);                       // No BASIC
    TEST(memory_peek(0xA000) == 0x55);
    TEST(memory_peek(0xE000) == MEMORY_BRK);
    memory_poke(1, 0x35);                       // No KERNAL, so no BASIC
    TEST(memory_peek(0xA000) == 0x55);
    TEST(memory_peek(0xE000) == 0x77);
    TEST(memory_peek(53281) >= 0xF0);           // I/O still
    memory_poke(1, 0x33);                       // The character set ROM
    TEST(memory_peek(0xD000) == chargen_rom_data[0]);
    TEST(memory_peek(0xDFFF) == chargen_rom_data[0xFFF]);
    memory_poke(53280, 0x12);                   // Goes to RAM below
    TEST(runtime.memory.ram[53280] == 0x12);
    memory_poke(1, 0x30);                       // All RAM
    TEST(memory_peek(0xD000) == runtime.memory.ram[0xD000]);
    TEST(memory_peek(53280) == 0x12);
    TEST(memory_peek(0xE000) == 0x77);
    memory_poke(0, 0);                          // All inputs: read as 1
    TEST(memory_peek(0xA000) == MEMORY_BRK);
    memory_poke(0, 0x2F);
    memory_poke(1, 0x37);
    TEST(memory_peek(53280) != 0x12);           // The I/O was not written
    memory_init();
}


void test_memory(void)
{
    test_memory_start();
    test_memory_port();
}
