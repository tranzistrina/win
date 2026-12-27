.text
.p2align 2
.globl kernel_enter
kernel_enter:
    msr daifset, #0xf
    mov sp, x0
    mov x29, xzr
    mov x30, xzr
    b kernel_main

