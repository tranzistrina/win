#ifndef WIN16_X86_H
#define WIN16_X86_H
#include <stdint.h>

/* Register order is the Intel three-bit encoding. Selectors are opaque to the core. */
enum x86_register { X86_AX, X86_CX, X86_DX, X86_BX, X86_SP, X86_BP, X86_SI, X86_DI };
enum x86_segment  { X86_ES, X86_CS, X86_SS, X86_DS };
enum x86_flag {
    X86_CF=0x0001, X86_PF=0x0004, X86_AF=0x0010, X86_ZF=0x0040,
    X86_SF=0x0080, X86_IF=0x0200, X86_DF=0x0400, X86_OF=0x0800
};
typedef struct x86_cpu { uint16_t r[8], s[4], ip, flags; } x86_cpu;
typedef enum x86_access { X86_READ, X86_WRITE, X86_EXEC } x86_access;
typedef enum x86_result {
    X86_OK=0, X86_STOP, X86_BUDGET, X86_MEMORY, X86_UNSUPPORTED,
    X86_INVALID, X86_PRIVILEGED, X86_INTERRUPT, X86_DIVIDE, X86_ARGUMENT
} x86_result;
typedef struct x86_fault {
    uint16_t cs, ip, selector, offset;
    uint8_t opcode, vector;
    x86_access access;
    uint32_t width;
} x86_fault;

typedef struct x86_bus {
    void *opaque;
    /* Return a stable span of at least length bytes with requested permission.
       On denial return NULL. Pointers stay valid for the duration of a step.
       No I/O or mutation: the map callback may be called more than once. */
    uint8_t *(*map)(void *opaque, uint16_t selector, uint16_t offset,
                    uint32_t length, x86_access access);
    /* Receives state with IP past the INT, no simulated hardware stack frame.
       Return OK to continue, STOP to yield the advanced state, any error to
       reject without committing CPU state. Rejection must be side-effect free. */
    x86_result (*interrupt)(void *opaque, x86_cpu *next, uint8_t vector);
    x86_fault *fault; /* optional; valid on failure, not a persistent CPU field */
} x86_bus;

void x86_reset(x86_cpu *cpu);
x86_result x86_step(x86_cpu *cpu, const x86_bus *bus);
/* Every successful instruction or REP iteration counts once (including STOP).
   Exhaustion returns BUDGET, leaves CPU resumable. No speculative next fetch. */
x86_result x86_run(x86_cpu *cpu, const x86_bus *bus, uint32_t budget, uint32_t *used);
const char *x86_result_name(x86_result result);
#endif
