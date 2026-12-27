.section .text.start,"ax",%progbits
.balign 4
.global _start
.type _start,%function
_start:
    ldr x0, =__bss_start
    ldr x1, =__bss_end
1:  cmp x0,x1
    b.hs 2f
    str xzr,[x0],#8
    b 1b
2:  ldr x0,=__stack_top
    mov sp,x0
    bl main
    bl exit
3:  wfe
    b 3b
.size _start,.-_start
.global test_semihost
.type test_semihost,%function
test_semihost:
    hlt #0xf000
    ret
.size test_semihost,.-test_semihost
.section .note.GNU-stack,"",%progbits
