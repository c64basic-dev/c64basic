#ifndef RUNTIME_CPU_H
#define RUNTIME_CPU_H

// Outside the runtime module, <runtime.h> is included instead of this header
#if !defined(RUNTIME_MODULE) && !defined(RUNTIME_H)
    #error "Outside the runtime module, include <runtime.h>, not <runtime/...>"
#endif

#include "util.h"


// The processor of the C64, a 6510, for machine code started with SYS and
// USR: the instructions of the 6502 that MOS documented, with decimal
// mode, reading and writing the memory through memory_peek() and
// memory_poke(). No interrupts come (etc/environment.txt), so the I flag
// does nothing, and the time an instruction takes is not counted. An
// instruction that MOS did not document stops the machine code, as BRK
// does (etc/memory.txt)


// The flags of the status register
#define CPU_C   0x01u   // Carry
#define CPU_Z   0x02u   // Zero
#define CPU_I   0x04u   // Interrupts disabled, which has no effect here
#define CPU_D   0x08u   // Decimal mode
#define CPU_B   0x10u   // Break, only in a copy pushed on the stack
#define CPU_U   0x20u   // Always set
#define CPU_V   0x40u   // Overflow
#define CPU_N   0x80u   // Negative


// Where SYS keeps the registers between calls, as on the C64: they are
// loaded from here before the machine code runs, and saved here after it
#define CPU_SAVE_A  780     // $030C
#define CPU_SAVE_X  781
#define CPU_SAVE_Y  782
#define CPU_SAVE_P  783


// The stack pointer when SYS starts machine code, about where it is on the
// C64, so the machine code has the stack below it
#define CPU_STACK   0xF8u


// The address that machine code returns to with its last RTS, where SYS
// returns to BASIC on the C64, inside its ROM
#define CPU_RETURN  0xE14Fu


// What a call into the ROM that the runtime does itself came to
typedef enum {
    cpu_trap_none,      // Not such a call: the instruction there is done
    cpu_trap_return,    // Done: the machine code goes on as after RTS
    cpu_trap_end,       // The program ends, as after a reset of the C64
} cpu_trap_result;


// The calls into the ROM that the runtime does itself, such as those of
// the KERNAL: called for each instruction at 'address' in $A000-$FFFF where
// a ROM is seen, not RAM, before it is done
typedef cpu_trap_result (*cpu_trap)(unsigned address);


// The registers, in runtime_globals. 'p' always has CPU_U set and CPU_B
// clear; the stack is page 1 of the memory, at 256 + 's'
typedef struct {
    unsigned char a;
    unsigned char x;
    unsigned char y;
    unsigned char s;
    unsigned char p;
    unsigned      pc;
    cpu_trap      trap;     // The calls the runtime does itself, or NULL
} cpu_state;


// Why the processor stopped
typedef enum {
    cpu_running,        // cpu_step(): the instruction was done
    cpu_returned,       // The machine code returned with its last RTS
    cpu_break,          // BRK at 'pc'
    cpu_illegal,        // An instruction MOS did not document at 'pc'
    cpu_ended,          // A call that ends the program, as a reset does
} cpu_stop;


// Do the instruction at the program counter. The program counter stays at
// the BRK or the instruction that was not documented, which is then not
// done
RT_EXTERN cpu_stop cpu_step(void);


// Call the machine code at 'address' as JSR does, with the registers as
// they are, and run it until its last RTS returns, which gives
// cpu_returned, or until it stops. Calls into the ROM go to 'trap' first
RT_EXTERN cpu_stop cpu_call(unsigned address);


#endif // RUNTIME_CPU_H
