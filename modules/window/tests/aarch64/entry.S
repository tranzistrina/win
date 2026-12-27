/* Freestanding module smoke only. Not a bootloader; no platform/UEFI integration. */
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
    bl wm_probe
3:  wfe
    b 3b
