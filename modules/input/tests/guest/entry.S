.text
.p2align 2
.globl hid_guest_enter
hid_guest_enter:
    msr daifset,#0xf
    mrs x1,CurrentEL
    cmp x1,#4
    b.ne 1f
    msr spsel,#1
1:  mov sp,x0
    mov x29,xzr
    mov x30,xzr
    b hid_guest_main
