/* Native QEMU virt integration smoke; only our own synthetic NE guest. */
.section .text.entry,"ax"
.global _start
_start:
    msr daifset, #0xf
    ldr x0, =__bss_start
    ldr x1, =__bss_end
1:  cmp x0, x1
    b.hs 2f
    str xzr, [x0], #8
    b 1b
2:  ldr x0, =__stack_top
    mov sp, x0
    bl main
    bl probe_done
3:  wfe
    b 3b
