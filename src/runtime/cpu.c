#include <runtime/cpu.h>
#include <runtime/init.h>
#include <runtime/memory.h>
#include <runtime/util.h>


// The 6510: the documented instructions of the 6502, NMOS, with the jump
// through a vector at the end of a page that takes its high byte from the
// start of the same page, and decimal mode as the NMOS chip has it, where
// N, V and Z of ADC come from the result before or without the decimal
// correction. The reads an instruction makes that have no use, such as of
// the wrong page before an index carries, are left out; no I/O here does
// anything on a read
//
// PERF: every read and write goes through the banks of the memory; machine
//       code in the programs this is for is small, and runs seldom


#define REG     (runtime.cpu)

#define READ(address)           memory_peek(address)
#define WRITE(address, value)   memory_poke((address), (value))


// The next byte of the instruction, and the next two as an address
static unsigned cpu_byte(void)
{
    unsigned value = READ(REG.pc);
    REG.pc = (REG.pc + 1u) & 0xFFFFu;
    return value;
}


static unsigned cpu_word(void)
{
    unsigned low = cpu_byte();
    return low | cpu_byte() << 8;
}


// A word at 'address' in the zero page, whose high byte wraps to 0 there
static unsigned cpu_zero_word(unsigned address)
{
    return READ(address & 0xFFu) | READ((address + 1u) & 0xFFu) << 8;
}


// The addresses of the modes of addressing
static unsigned cpu_zp(void)
{
    return cpu_byte();
}


static unsigned cpu_zpx(void)
{
    return (cpu_byte() + REG.x) & 0xFFu;
}


static unsigned cpu_zpy(void)
{
    return (cpu_byte() + REG.y) & 0xFFu;
}


static unsigned cpu_abs(void)
{
    return cpu_word();
}


static unsigned cpu_absx(void)
{
    return (cpu_word() + REG.x) & 0xFFFFu;
}


static unsigned cpu_absy(void)
{
    return (cpu_word() + REG.y) & 0xFFFFu;
}


static unsigned cpu_indx(void)
{
    return cpu_zero_word(cpu_byte() + REG.x);
}


static unsigned cpu_indy(void)
{
    return (cpu_zero_word(cpu_byte()) + REG.y) & 0xFFFFu;
}


// The stack, page 1
static void cpu_push(unsigned value)
{
    WRITE(0x100u | REG.s, value & 0xFFu);
    REG.s = (unsigned char)(REG.s - 1u);
}


static unsigned cpu_pull(void)
{
    REG.s = (unsigned char)(REG.s + 1u);
    return READ(0x100u | REG.s);
}


// Set N and Z from 'value', and give it back as a byte
static unsigned char cpu_nz(unsigned value)
{
    value &= 0xFFu;
    REG.p = (unsigned char)((REG.p & ~(CPU_N | CPU_Z)) | (value & CPU_N) | (value ? 0u : CPU_Z));
    return (unsigned char)value;
}


// Set or clear 'flag'
static void cpu_flag(unsigned flag, bool set)
{
    REG.p = (unsigned char)(set ? REG.p | flag : REG.p & ~flag);
}


static void cpu_adc(unsigned value)
{
    unsigned a = REG.a;
    unsigned carry = REG.p & CPU_C;
    unsigned sum = a + value + carry;
    if (!(REG.p & CPU_D)) {
        cpu_flag(CPU_V, (~(a ^ value) & (a ^ sum) & 0x80u) != 0);
        cpu_flag(CPU_C, sum > 0xFFu);
        REG.a = cpu_nz(sum);
        return;
    }
    unsigned low = (a & 0x0Fu) + (value & 0x0Fu) + carry;
    if (low >= 0x0Au) {
        low = ((low + 0x06u) & 0x0Fu) + 0x10u;
    }
    unsigned result = (a & 0xF0u) + (value & 0xF0u) + low;
    cpu_nz(result);
    cpu_flag(CPU_Z, (sum & 0xFFu) == 0);
    cpu_flag(CPU_V, (~(a ^ value) & (a ^ result) & 0x80u) != 0);
    if (result >= 0xA0u) {
        result += 0x60u;
    }
    cpu_flag(CPU_C, result >= 0x100u);
    REG.a = (unsigned char)result;
}


static void cpu_sbc(unsigned value)
{
    unsigned a = REG.a;
    unsigned borrow = (REG.p & CPU_C) ^ 1u;
    unsigned diff = a - value - borrow;
    cpu_flag(CPU_V, ((a ^ value) & (a ^ diff) & 0x80u) != 0);
    cpu_flag(CPU_C, diff < 0x100u);
    unsigned char binary = cpu_nz(diff);
    if (!(REG.p & CPU_D)) {
        REG.a = binary;
        return;
    }
    int low = (int)(a & 0x0Fu) - (int)(value & 0x0Fu) - (int)borrow;
    if (low < 0) {
        low = ((low - 0x06) & 0x0F) - 0x10;
    }
    int result = (int)(a & 0xF0u) - (int)(value & 0xF0u) + low;
    if (result < 0) {
        result -= 0x60;
    }
    REG.a = (unsigned char)(result & 0xFF);
}


static void cpu_compare(unsigned reg, unsigned value)
{
    cpu_flag(CPU_C, reg >= value);
    cpu_nz(reg - value);
}


static void cpu_bit(unsigned value)
{
    REG.p = (unsigned char)((REG.p & ~(CPU_N | CPU_V | CPU_Z)) | (value & (CPU_N | CPU_V))
                            | ((REG.a & value) ? 0u : CPU_Z));
}


static unsigned cpu_asl(unsigned value)
{
    cpu_flag(CPU_C, (value & 0x80u) != 0);
    return cpu_nz(value << 1);
}


static unsigned cpu_lsr(unsigned value)
{
    cpu_flag(CPU_C, (value & 0x01u) != 0);
    return cpu_nz(value >> 1);
}


static unsigned cpu_rol(unsigned value)
{
    unsigned carry = REG.p & CPU_C;
    cpu_flag(CPU_C, (value & 0x80u) != 0);
    return cpu_nz(value << 1 | carry);
}


static unsigned cpu_ror(unsigned value)
{
    unsigned carry = REG.p & CPU_C;
    cpu_flag(CPU_C, (value & 0x01u) != 0);
    return cpu_nz(value >> 1 | carry << 7);
}


// A branch, taken if 'taken'
static void cpu_branch(bool taken)
{
    unsigned offset = cpu_byte();
    if (taken) {
        REG.pc = (REG.pc + offset - ((offset & 0x80u) << 1)) & 0xFFFFu;
    }
}


// A read, change and write of the memory at 'address' with 'op'
#define RMW(address, op) \
    do { \
        unsigned at_ = (address); \
        WRITE(at_, op(READ(at_))); \
    } while (0)


static unsigned cpu_inc(unsigned value)
{
    return cpu_nz(value + 1u);
}


static unsigned cpu_dec(unsigned value)
{
    return cpu_nz(value - 1u);
}


RT_STATIC cpu_stop cpu_step(void)
{
    unsigned at = REG.pc;
    unsigned opcode = cpu_byte();
    unsigned address;
    switch (opcode) {
        // Loads and stores
        case 0xA9: REG.a = cpu_nz(cpu_byte()); break;
        case 0xA5: REG.a = cpu_nz(READ(cpu_zp())); break;
        case 0xB5: REG.a = cpu_nz(READ(cpu_zpx())); break;
        case 0xAD: REG.a = cpu_nz(READ(cpu_abs())); break;
        case 0xBD: REG.a = cpu_nz(READ(cpu_absx())); break;
        case 0xB9: REG.a = cpu_nz(READ(cpu_absy())); break;
        case 0xA1: REG.a = cpu_nz(READ(cpu_indx())); break;
        case 0xB1: REG.a = cpu_nz(READ(cpu_indy())); break;
        case 0xA2: REG.x = cpu_nz(cpu_byte()); break;
        case 0xA6: REG.x = cpu_nz(READ(cpu_zp())); break;
        case 0xB6: REG.x = cpu_nz(READ(cpu_zpy())); break;
        case 0xAE: REG.x = cpu_nz(READ(cpu_abs())); break;
        case 0xBE: REG.x = cpu_nz(READ(cpu_absy())); break;
        case 0xA0: REG.y = cpu_nz(cpu_byte()); break;
        case 0xA4: REG.y = cpu_nz(READ(cpu_zp())); break;
        case 0xB4: REG.y = cpu_nz(READ(cpu_zpx())); break;
        case 0xAC: REG.y = cpu_nz(READ(cpu_abs())); break;
        case 0xBC: REG.y = cpu_nz(READ(cpu_absx())); break;
        case 0x85: WRITE(cpu_zp(), REG.a); break;
        case 0x95: WRITE(cpu_zpx(), REG.a); break;
        case 0x8D: WRITE(cpu_abs(), REG.a); break;
        case 0x9D: WRITE(cpu_absx(), REG.a); break;
        case 0x99: WRITE(cpu_absy(), REG.a); break;
        case 0x81: WRITE(cpu_indx(), REG.a); break;
        case 0x91: WRITE(cpu_indy(), REG.a); break;
        case 0x86: WRITE(cpu_zp(), REG.x); break;
        case 0x96: WRITE(cpu_zpy(), REG.x); break;
        case 0x8E: WRITE(cpu_abs(), REG.x); break;
        case 0x84: WRITE(cpu_zp(), REG.y); break;
        case 0x94: WRITE(cpu_zpx(), REG.y); break;
        case 0x8C: WRITE(cpu_abs(), REG.y); break;

        // Transfers and the stack
        case 0xAA: REG.x = cpu_nz(REG.a); break;
        case 0xA8: REG.y = cpu_nz(REG.a); break;
        case 0x8A: REG.a = cpu_nz(REG.x); break;
        case 0x98: REG.a = cpu_nz(REG.y); break;
        case 0xBA: REG.x = cpu_nz(REG.s); break;
        case 0x9A: REG.s = REG.x; break;
        case 0x48: cpu_push(REG.a); break;
        case 0x68: REG.a = cpu_nz(cpu_pull()); break;
        case 0x08: cpu_push(REG.p | CPU_B | CPU_U); break;
        case 0x28: REG.p = (unsigned char)((cpu_pull() & ~CPU_B) | CPU_U); break;

        // Arithmetic
        case 0x69: cpu_adc(cpu_byte()); break;
        case 0x65: cpu_adc(READ(cpu_zp())); break;
        case 0x75: cpu_adc(READ(cpu_zpx())); break;
        case 0x6D: cpu_adc(READ(cpu_abs())); break;
        case 0x7D: cpu_adc(READ(cpu_absx())); break;
        case 0x79: cpu_adc(READ(cpu_absy())); break;
        case 0x61: cpu_adc(READ(cpu_indx())); break;
        case 0x71: cpu_adc(READ(cpu_indy())); break;
        case 0xE9: cpu_sbc(cpu_byte()); break;
        case 0xE5: cpu_sbc(READ(cpu_zp())); break;
        case 0xF5: cpu_sbc(READ(cpu_zpx())); break;
        case 0xED: cpu_sbc(READ(cpu_abs())); break;
        case 0xFD: cpu_sbc(READ(cpu_absx())); break;
        case 0xF9: cpu_sbc(READ(cpu_absy())); break;
        case 0xE1: cpu_sbc(READ(cpu_indx())); break;
        case 0xF1: cpu_sbc(READ(cpu_indy())); break;
        case 0xC9: cpu_compare(REG.a, cpu_byte()); break;
        case 0xC5: cpu_compare(REG.a, READ(cpu_zp())); break;
        case 0xD5: cpu_compare(REG.a, READ(cpu_zpx())); break;
        case 0xCD: cpu_compare(REG.a, READ(cpu_abs())); break;
        case 0xDD: cpu_compare(REG.a, READ(cpu_absx())); break;
        case 0xD9: cpu_compare(REG.a, READ(cpu_absy())); break;
        case 0xC1: cpu_compare(REG.a, READ(cpu_indx())); break;
        case 0xD1: cpu_compare(REG.a, READ(cpu_indy())); break;
        case 0xE0: cpu_compare(REG.x, cpu_byte()); break;
        case 0xE4: cpu_compare(REG.x, READ(cpu_zp())); break;
        case 0xEC: cpu_compare(REG.x, READ(cpu_abs())); break;
        case 0xC0: cpu_compare(REG.y, cpu_byte()); break;
        case 0xC4: cpu_compare(REG.y, READ(cpu_zp())); break;
        case 0xCC: cpu_compare(REG.y, READ(cpu_abs())); break;

        // Logic
        case 0x29: REG.a = cpu_nz(REG.a & cpu_byte()); break;
        case 0x25: REG.a = cpu_nz(REG.a & READ(cpu_zp())); break;
        case 0x35: REG.a = cpu_nz(REG.a & READ(cpu_zpx())); break;
        case 0x2D: REG.a = cpu_nz(REG.a & READ(cpu_abs())); break;
        case 0x3D: REG.a = cpu_nz(REG.a & READ(cpu_absx())); break;
        case 0x39: REG.a = cpu_nz(REG.a & READ(cpu_absy())); break;
        case 0x21: REG.a = cpu_nz(REG.a & READ(cpu_indx())); break;
        case 0x31: REG.a = cpu_nz(REG.a & READ(cpu_indy())); break;
        case 0x09: REG.a = cpu_nz(REG.a | cpu_byte()); break;
        case 0x05: REG.a = cpu_nz(REG.a | READ(cpu_zp())); break;
        case 0x15: REG.a = cpu_nz(REG.a | READ(cpu_zpx())); break;
        case 0x0D: REG.a = cpu_nz(REG.a | READ(cpu_abs())); break;
        case 0x1D: REG.a = cpu_nz(REG.a | READ(cpu_absx())); break;
        case 0x19: REG.a = cpu_nz(REG.a | READ(cpu_absy())); break;
        case 0x01: REG.a = cpu_nz(REG.a | READ(cpu_indx())); break;
        case 0x11: REG.a = cpu_nz(REG.a | READ(cpu_indy())); break;
        case 0x49: REG.a = cpu_nz(REG.a ^ cpu_byte()); break;
        case 0x45: REG.a = cpu_nz(REG.a ^ READ(cpu_zp())); break;
        case 0x55: REG.a = cpu_nz(REG.a ^ READ(cpu_zpx())); break;
        case 0x4D: REG.a = cpu_nz(REG.a ^ READ(cpu_abs())); break;
        case 0x5D: REG.a = cpu_nz(REG.a ^ READ(cpu_absx())); break;
        case 0x59: REG.a = cpu_nz(REG.a ^ READ(cpu_absy())); break;
        case 0x41: REG.a = cpu_nz(REG.a ^ READ(cpu_indx())); break;
        case 0x51: REG.a = cpu_nz(REG.a ^ READ(cpu_indy())); break;
        case 0x24: cpu_bit(READ(cpu_zp())); break;
        case 0x2C: cpu_bit(READ(cpu_abs())); break;

        // Increments and decrements
        case 0xE6: RMW(cpu_zp(), cpu_inc); break;
        case 0xF6: RMW(cpu_zpx(), cpu_inc); break;
        case 0xEE: RMW(cpu_abs(), cpu_inc); break;
        case 0xFE: RMW(cpu_absx(), cpu_inc); break;
        case 0xC6: RMW(cpu_zp(), cpu_dec); break;
        case 0xD6: RMW(cpu_zpx(), cpu_dec); break;
        case 0xCE: RMW(cpu_abs(), cpu_dec); break;
        case 0xDE: RMW(cpu_absx(), cpu_dec); break;
        case 0xE8: REG.x = cpu_nz(REG.x + 1u); break;
        case 0xC8: REG.y = cpu_nz(REG.y + 1u); break;
        case 0xCA: REG.x = cpu_nz(REG.x - 1u); break;
        case 0x88: REG.y = cpu_nz(REG.y - 1u); break;

        // Shifts and rotations
        case 0x0A: REG.a = (unsigned char)cpu_asl(REG.a); break;
        case 0x06: RMW(cpu_zp(), cpu_asl); break;
        case 0x16: RMW(cpu_zpx(), cpu_asl); break;
        case 0x0E: RMW(cpu_abs(), cpu_asl); break;
        case 0x1E: RMW(cpu_absx(), cpu_asl); break;
        case 0x4A: REG.a = (unsigned char)cpu_lsr(REG.a); break;
        case 0x46: RMW(cpu_zp(), cpu_lsr); break;
        case 0x56: RMW(cpu_zpx(), cpu_lsr); break;
        case 0x4E: RMW(cpu_abs(), cpu_lsr); break;
        case 0x5E: RMW(cpu_absx(), cpu_lsr); break;
        case 0x2A: REG.a = (unsigned char)cpu_rol(REG.a); break;
        case 0x26: RMW(cpu_zp(), cpu_rol); break;
        case 0x36: RMW(cpu_zpx(), cpu_rol); break;
        case 0x2E: RMW(cpu_abs(), cpu_rol); break;
        case 0x3E: RMW(cpu_absx(), cpu_rol); break;
        case 0x6A: REG.a = (unsigned char)cpu_ror(REG.a); break;
        case 0x66: RMW(cpu_zp(), cpu_ror); break;
        case 0x76: RMW(cpu_zpx(), cpu_ror); break;
        case 0x6E: RMW(cpu_abs(), cpu_ror); break;
        case 0x7E: RMW(cpu_absx(), cpu_ror); break;

        // Jumps and subroutines
        case 0x4C: REG.pc = cpu_abs(); break;
        case 0x6C:
            address = cpu_abs();
            REG.pc = READ(address) | READ((address & 0xFF00u) | ((address + 1u) & 0xFFu)) << 8;
            break;
        case 0x20:
            address = cpu_abs();
            cpu_push((REG.pc - 1u) >> 8);
            cpu_push(REG.pc - 1u);
            REG.pc = address;
            break;
        case 0x60:
            address = cpu_pull();
            address |= cpu_pull() << 8;
            REG.pc = (address + 1u) & 0xFFFFu;
            break;
        case 0x40:
            REG.p = (unsigned char)((cpu_pull() & ~CPU_B) | CPU_U);
            address = cpu_pull();
            REG.pc = address | cpu_pull() << 8;
            break;

        // Branches
        case 0x10: cpu_branch(!(REG.p & CPU_N)); break;
        case 0x30: cpu_branch(REG.p & CPU_N); break;
        case 0x50: cpu_branch(!(REG.p & CPU_V)); break;
        case 0x70: cpu_branch(REG.p & CPU_V); break;
        case 0x90: cpu_branch(!(REG.p & CPU_C)); break;
        case 0xB0: cpu_branch(REG.p & CPU_C); break;
        case 0xD0: cpu_branch(!(REG.p & CPU_Z)); break;
        case 0xF0: cpu_branch(REG.p & CPU_Z); break;

        // Flags
        case 0x18: cpu_flag(CPU_C, false); break;
        case 0x38: cpu_flag(CPU_C, true); break;
        case 0x58: cpu_flag(CPU_I, false); break;
        case 0x78: cpu_flag(CPU_I, true); break;
        case 0xB8: cpu_flag(CPU_V, false); break;
        case 0xD8: cpu_flag(CPU_D, false); break;
        case 0xF8: cpu_flag(CPU_D, true); break;

        case 0xEA: break;

        case 0x00:
            REG.pc = at;
            return cpu_break;
        default:
            REG.pc = at;
            return cpu_illegal;
    }
    return cpu_running;
}


RT_STATIC cpu_stop cpu_call(unsigned address)
{
    cpu_push((CPU_RETURN - 1u) >> 8);
    cpu_push(CPU_RETURN - 1u);
    REG.pc = address & 0xFFFFu;
    for (;;) {
        if (REG.pc == CPU_RETURN) {
            return cpu_returned;
        }
        if (REG.pc >= 0xA000u && REG.trap && memory_rom_at(REG.pc)) {
            cpu_trap_result done = REG.trap(REG.pc);
            if (done == cpu_trap_end) {
                return cpu_ended;
            }
            if (done == cpu_trap_return) {
                unsigned back = cpu_pull();
                back |= cpu_pull() << 8;
                REG.pc = (back + 1u) & 0xFFFFu;
                continue;
            }
        }
        cpu_stop stop = cpu_step();
        if (stop != cpu_running) {
            return stop;
        }
    }
}
