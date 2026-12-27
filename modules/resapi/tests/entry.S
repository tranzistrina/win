.section .text.start,"ax",%progbits
.global _start
_start:
    ldr x0, =__stack_end
    mov sp,x0
    bl res_arm_probe
    mov x19,x0
    cmp x0,#0
    adr x1,pass
    adr x2,fail
    csel x1,x1,x2,eq
    mov x0,#4
    hlt #0xf000
    sub sp,sp,#16
    mov x2,#0x26
    movk x2,#2,lsl #16
    stp x2,x19,[sp]
    mov x1,sp
    mov x0,#0x20
    hlt #0xf000
loop: b loop
pass: .asciz "RESAPI ARM64 PASS: real NE parse and five guest resource hooks\n"
fail: .asciz "RESAPI ARM64 FAIL\n"
