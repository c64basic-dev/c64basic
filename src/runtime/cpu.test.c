#include <runtime/cpu.h>
#include <runtime/init.h>
#include <runtime/memory.h>
#include <stdbool.h>
#include <string.h>
#include <testing.h>
#include "test_runtime.h"


// The machine code of each test is written as a monitor lists it: the
// address, the bytes in hexadecimal, and the instruction, which is there for
// the reader only. The bytes go into the memory, and each test then checks
// the registers and the memory after cpu_call() of the first address


// The value of hexadecimal digit 'c', or -1
static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}


// Put the machine code of 'listing' into the memory, and give the address
// of its first line
static unsigned load(const char* listing)
{
    unsigned first = 0;
    bool any = false;
    for (const char* p = listing; *p;) {
        unsigned address = 0;
        for (int i = 0; i < 4; ++i) {
            address = address << 4 | (unsigned)hex_digit(*p++);
        }
        if (!any) {
            first = address;
            any = true;
        }
        for (;;) {
            while (*p == ' ') {
                ++p;
            }
            int high = hex_digit(p[0]);
            int low = hex_digit(p[1]);
            if (high < 0 || low < 0 || p[2] != ' ') {
                break;
            }
            memory_poke(address++, (unsigned)(high << 4 | low));
            p += 2;
        }
        while (*p && *p++ != '\n') {
            // The instruction, for the reader
        }
    }
    return first;
}


// Start from a known state, and run 'listing'
static cpu_stop run(const char* listing)
{
    memory_init();
    memset(&runtime.cpu, 0, sizeof(runtime.cpu));
    runtime.cpu.p = CPU_U;
    runtime.cpu.s = CPU_STACK;
    return cpu_call(load(listing));
}


static void test_cpu_load_store(void)
{
    TEST(run("C000  A9 42     LDA #$42\n"
             "C002  85 FB     STA $FB\n"
             "C004  A6 FB     LDX $FB\n"
             "C006  E8        INX\n"
             "C007  8E 00 C1  STX $C100\n"
             "C00A  AC 00 C1  LDY $C100\n"
             "C00D  C8        INY\n"
             "C00E  98        TYA\n"
             "C00F  A2 00     LDX #$00\n"
             "C011  60        RTS\n") == cpu_returned);
    TEST(runtime.cpu.a == 0x44 && runtime.cpu.x == 0 && runtime.cpu.y == 0x44);
    TEST(runtime.cpu.p & CPU_Z);
    TEST(memory_peek(0xFB) == 0x42 && memory_peek(0xC100) == 0x43);
    TEST(runtime.cpu.s == CPU_STACK);
}


// A store to the screen memory goes through its bank, as a POKE does
static void test_cpu_screen(void)
{
    TEST(run("C000  A9 01     LDA #$01\n"
             "C002  8D 00 04  STA $0400\n"
             "C005  60        RTS\n") == cpu_returned);
    TEST(memory_peek(1024) == 1);
}


static void test_cpu_binary(void)
{
    // 80 + 80 overflows into the sign; 1 - 2 borrows
    TEST(run("C000  18        CLC\n"
             "C001  A9 50     LDA #$50\n"
             "C003  69 50     ADC #$50\n"
             "C005  60        RTS\n") == cpu_returned);
    TEST(runtime.cpu.a == 0xA0);
    TEST((runtime.cpu.p & (CPU_N | CPU_V | CPU_C | CPU_Z)) == (CPU_N | CPU_V));
    TEST(run("C000  38        SEC\n"
             "C001  A9 01     LDA #$01\n"
             "C003  E9 02     SBC #$02\n"
             "C005  60        RTS\n") == cpu_returned);
    TEST(runtime.cpu.a == 0xFF);
    TEST((runtime.cpu.p & (CPU_N | CPU_V | CPU_C | CPU_Z)) == CPU_N);
    TEST(run("C000  38        SEC\n"
             "C001  A9 FF     LDA #$FF\n"
             "C003  69 00     ADC #$00\n"
             "C005  60        RTS\n") == cpu_returned);
    TEST(runtime.cpu.a == 0);
    TEST((runtime.cpu.p & (CPU_N | CPU_V | CPU_C | CPU_Z)) == (CPU_C | CPU_Z));
}


// Decimal mode, as the NMOS 6502 has it: N and Z of ADC come from before
// the correction, so 99 + 1 is 0 with carry, but Z clear
static void test_cpu_decimal(void)
{
    TEST(run("C000  F8        SED\n"
             "C001  18        CLC\n"
             "C002  A9 15     LDA #$15\n"
             "C004  69 27     ADC #$27\n"
             "C006  D8        CLD\n"
             "C007  60        RTS\n") == cpu_returned);
    TEST(runtime.cpu.a == 0x42 && !(runtime.cpu.p & CPU_C));
    TEST(run("C000  F8        SED\n"
             "C001  18        CLC\n"
             "C002  A9 99     LDA #$99\n"
             "C004  69 01     ADC #$01\n"
             "C006  60        RTS\n") == cpu_returned);
    TEST(runtime.cpu.a == 0x00 && (runtime.cpu.p & CPU_C) && !(runtime.cpu.p & CPU_Z));
    TEST(run("C000  F8        SED\n"
             "C001  38        SEC\n"
             "C002  A9 42     LDA #$42\n"
             "C004  E9 15     SBC #$15\n"
             "C006  60        RTS\n") == cpu_returned);
    TEST(runtime.cpu.a == 0x27 && (runtime.cpu.p & CPU_C));
    TEST(run("C000  F8        SED\n"
             "C001  38        SEC\n"
             "C002  A9 00     LDA #$00\n"
             "C004  E9 01     SBC #$01\n"
             "C006  60        RTS\n") == cpu_returned);
    TEST(runtime.cpu.a == 0x99 && !(runtime.cpu.p & CPU_C));
    // Not a decimal digit: $0F + 1 gives $16, as a 6510 does
    TEST(run("C000  F8        SED\n"
             "C001  18        CLC\n"
             "C002  A9 0F     LDA #$0F\n"
             "C004  69 01     ADC #$01\n"
             "C006  60        RTS\n") == cpu_returned);
    TEST(runtime.cpu.a == 0x16);
}


// The modes of addressing through the zero page: ($F0,X) wraps around in it
static void test_cpu_indirect(void)
{
    TEST(run("C000  A9 34     LDA #$34\n"
             "C002  85 02     STA $02\n"
             "C004  A9 C1     LDA #$C1\n"
             "C006  85 03     STA $03\n"
             "C008  A9 66     LDA #$66\n"
             "C00A  8D 34 C1  STA $C134\n"
             "C00D  A9 77     LDA #$77\n"
             "C00F  8D 39 C1  STA $C139\n"
             "C012  A2 12     LDX #$12\n"
             "C014  A1 F0     LDA ($F0,X)\n"
             "C016  85 FB     STA $FB\n"
             "C018  A0 05     LDY #$05\n"
             "C01A  B1 02     LDA ($02),Y\n"
             "C01C  85 FC     STA $FC\n"
             "C01E  60        RTS\n") == cpu_returned);
    TEST(memory_peek(0xFB) == 0x66);    // ($F0,X) is ($02): $C134
    TEST(memory_peek(0xFC) == 0x77);    // ($02),Y is $C134 + 5
}


// JMP ($C0FF) takes the high byte from $C000, not $C100, as the NMOS chip
// does
static void test_cpu_jump(void)
{
    TEST(run("C000  4C 10 C0  JMP $C010\n"
             "C010  A9 20     LDA #$20\n"
             "C012  8D FF C0  STA $C0FF\n"
             "C015  6C FF C0  JMP ($C0FF)\n"
             "C018  00        BRK\n"
             "4C20  A9 4C     LDA #$4C\n"
             "4C22  60        RTS\n") == cpu_returned);
    TEST(runtime.cpu.a == 0x4C);
}


// A subroutine, the stack, and the B flag only in what PHP pushes
static void test_cpu_stack(void)
{
    TEST(run("C000  20 10 C0  JSR $C010\n"
             "C003  85 FB     STA $FB\n"
             "C005  60        RTS\n"
             "C010  A9 99     LDA #$99\n"
             "C012  08        PHP\n"
             "C013  68        PLA\n"
             "C014  85 FC     STA $FC\n"
             "C016  A9 12     LDA #$12\n"
             "C018  60        RTS\n") == cpu_returned);
    TEST(memory_peek(0xFB) == 0x12);
    TEST(memory_peek(0xFC) == (CPU_N | CPU_B | CPU_U));
    TEST(runtime.cpu.s == CPU_STACK);
    // RTS goes to the address on the stack plus 1
    TEST(run("C000  A9 C0     LDA #$C0\n"
             "C002  48        PHA\n"
             "C003  A9 0F     LDA #$0F\n"
             "C005  48        PHA\n"
             "C006  60        RTS\n"
             "C010  A9 4C     LDA #$4C\n"
             "C012  60        RTS\n") == cpu_returned);
    TEST(runtime.cpu.a == 0x4C);
    // PLP takes all flags but B
    TEST(run("C000  A9 FF     LDA #$FF\n"
             "C002  48        PHA\n"
             "C003  28        PLP\n"
             "C004  08        PHP\n"
             "C005  68        PLA\n"
             "C006  60        RTS\n") == cpu_returned);
    TEST(runtime.cpu.a == 0xFF);
    TEST(runtime.cpu.p == (0xFF & ~CPU_B & ~CPU_Z));
}


// A loop with a branch back: 1 + 2 + ... + 10
static void test_cpu_loop(void)
{
    TEST(run("C000  A9 00     LDA #$00\n"
             "C002  A2 0A     LDX #$0A\n"
             "C004  18        CLC\n"
             "C005  86 FB     STX $FB\n"
             "C007  65 FB     ADC $FB\n"
             "C009  CA        DEX\n"
             "C00A  D0 F8     BNE $C004\n"
             "C00C  60        RTS\n") == cpu_returned);
    TEST(runtime.cpu.a == 55);
}


// Shifts and rotations through the carry, and BIT
static void test_cpu_shifts(void)
{
    TEST(run("C000  A9 81     LDA #$81\n"
             "C002  85 FB     STA $FB\n"
             "C004  06 FB     ASL $FB\n"
             "C006  26 FB     ROL $FB\n"
             "C008  66 FB     ROR $FB\n"
             "C00A  4A        LSR\n"
             "C00B  6A        ROR\n"
             "C00C  24 FB     BIT $FB\n"
             "C00E  60        RTS\n") == cpu_returned);
    TEST(memory_peek(0xFB) == 0x02);
    TEST(runtime.cpu.a == 0xA0);
    TEST((runtime.cpu.p & (CPU_N | CPU_V | CPU_Z | CPU_C)) == CPU_Z);
}


// BRK and an instruction that MOS did not document stop, at their address
static void test_cpu_stops(void)
{
    TEST(run("C000  EA        NOP\n"
             "C001  00        BRK\n") == cpu_break);
    TEST(runtime.cpu.pc == 0xC001);
    TEST(run("C000  EA        NOP\n"
             "C001  A7 FB     LAX $FB\n") == cpu_illegal);
    TEST(runtime.cpu.pc == 0xC001);
    // BASIC and the KERNAL are all BRK
    TEST(run("C000  4C D2 FF  JMP $FFD2\n") == cpu_break);
    TEST(runtime.cpu.pc == 0xFFD2);
    memory_init();
}


void test_cpu(void)
{
    test_cpu_load_store();
    test_cpu_screen();
    test_cpu_binary();
    test_cpu_decimal();
    test_cpu_indirect();
    test_cpu_jump();
    test_cpu_stack();
    test_cpu_loop();
    test_cpu_shifts();
    test_cpu_stops();
}
