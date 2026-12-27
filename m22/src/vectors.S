.text
/* AArch64 vector base must be 2048-aligned, 16 slots * 128 bytes.
 * Each slot branches to its own stub preserving x0 before encoding vector id.
 */
.p2align 11
.globl exception_vectors
exception_vectors:
.macro slot n
    .p2align 7
    b vector_\n
.endm
slot 0
slot 1
slot 2
slot 3
slot 4
slot 5
slot 6
slot 7
slot 8
slot 9
slot 10
slot 11
slot 12
slot 13
slot 14
slot 15
.p2align 7
.globl exception_vectors_end
exception_vectors_end:
.macro stub n
vector_\n:
    sub sp,sp,#288
    stp x0,x1,[sp,#0]
    mov x0,#\n
    b vector_common
.endm
stub 0
stub 1
stub 2
stub 3
stub 4
stub 5
stub 6
stub 7
stub 8
stub 9
stub 10
stub 11
stub 12
stub 13
stub 14
stub 15
vector_common:
    stp x2,x3,[sp,#16]
    stp x4,x5,[sp,#32]
    stp x6,x7,[sp,#48]
    stp x8,x9,[sp,#64]
    stp x10,x11,[sp,#80]
    stp x12,x13,[sp,#96]
    stp x14,x15,[sp,#112]
    stp x16,x17,[sp,#128]
    stp x18,x19,[sp,#144]
    stp x20,x21,[sp,#160]
    stp x22,x23,[sp,#176]
    stp x24,x25,[sp,#192]
    stp x26,x27,[sp,#208]
    stp x28,x29,[sp,#224]
    stp x30,x0,[sp,#240]
    mrs x0,elr_el1
    mrs x1,spsr_el1
    stp x0,x1,[sp,#256]
    mrs x0,esr_el1
    mrs x1,far_el1
    stp x0,x1,[sp,#272]
    mov x0,sp
    bl trap_handler
    ldp x0,x1,[sp,#256]
    msr elr_el1,x0
    msr spsr_el1,x1
    ldp x30,xzr,[sp,#240]
    ldp x28,x29,[sp,#224]
    ldp x26,x27,[sp,#208]
    ldp x24,x25,[sp,#192]
    ldp x22,x23,[sp,#176]
    ldp x20,x21,[sp,#160]
    ldp x18,x19,[sp,#144]
    ldp x16,x17,[sp,#128]
    ldp x14,x15,[sp,#112]
    ldp x12,x13,[sp,#96]
    ldp x10,x11,[sp,#80]
    ldp x8,x9,[sp,#64]
    ldp x6,x7,[sp,#48]
    ldp x4,x5,[sp,#32]
    ldp x2,x3,[sp,#16]
    ldp x0,x1,[sp,#0]
    add sp,sp,#288
    eret

.p2align 2
.globl brk_probe
brk_probe:
    stp x19,x28,[sp,#-16]!
    mov x0,#0x1234
    mov x9,#0x5678
    mov x16,#0xabcd
    mov x19,#0x2468
    mov x28,#0x3579
    mov x13,x30
    cmp x0,x0
.globl brk_site
brk_site:
    brk #0x361
    b.ne probe_fail
    mov x10,#0x1234
    cmp x0,x10
    b.ne probe_fail
    mov x10,#0x5678
    cmp x9,x10
    b.ne probe_fail
    mov x10,#0xabcd
    cmp x16,x10
    b.ne probe_fail
    mov x10,#0x2468
    cmp x19,x10
    b.ne probe_fail
    mov x10,#0x3579
    cmp x28,x10
    b.ne probe_fail
    cmp x30,x13
    b.ne probe_fail
    mov w0,#1
    b probe_end
probe_fail:
    mov w0,#0
probe_end:
    ldp x19,x28,[sp],#16
    ret

