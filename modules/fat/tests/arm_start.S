/* QEMU virt test harness only, never linked into the desktop or EFI binary. */
.section .text.boot,"ax"
.global _start
_start:
    ldr x0, =__stack_top
    mov sp, x0
    bl fat_guest_main
1:  wfe
    b 1b
