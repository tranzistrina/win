.section .text.start,"ax",%progbits
.global _start
_start:
    ldr x0,=__bss_start
    ldr x1,=__bss_end
1:  cmp x0,x1
    b.hs 2f
    str xzr,[x0],#8
    b 1b
2:  ldr x1,=__stack_top
    mov sp,x1
    bl main
    sub sp,sp,#16
    mov x2,#0x26
    movk x2,#2,lsl#16
    stp x2,x0,[sp]
    mov x0,#0x20
    mov x1,sp
    hlt #0xf000
3:  wfe
    b 3b
