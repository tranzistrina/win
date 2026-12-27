/* Optional test-only native AMD64 oracle, SysV ABI. Never linked into guest. */
.text
.global x86_native_shift
.type x86_native_shift,@function
x86_native_shift:
    movl %ecx, %r8d
    movl %edx, %ecx
    movl %esi, %eax
    leaq .Ltbl(%rip), %r9
    movslq (%r9,%rdi,4), %rdx
    addq %r9,%rdx
    btl $0,%r8d
    jmp *%rdx
.macro ops n, name
.Lb\n:
    \name\()b %cl,%al
    jmp .Lflags
.Lw\n:
    \name\()w %cl,%ax
    jmp .Lflags
.endm
    ops 0,rol
    ops 1,ror
    ops 2,rcl
    ops 3,rcr
    ops 4,shl
    ops 5,shr
    ops 7,sar
.Lflags:
    pushfq
    popq %r11
    shll $16,%r11d
    movzwl %ax,%eax
    orl %r11d,%eax
    ret
.align 4
.Ltbl:
    .long .Lb0-.Ltbl,.Lw0-.Ltbl,.Lb1-.Ltbl,.Lw1-.Ltbl
    .long .Lb2-.Ltbl,.Lw2-.Ltbl,.Lb3-.Ltbl,.Lw3-.Ltbl
    .long .Lb4-.Ltbl,.Lw4-.Ltbl,.Lb5-.Ltbl,.Lw5-.Ltbl
    .long .Lflags-.Ltbl,.Lflags-.Ltbl,.Lb7-.Ltbl,.Lw7-.Ltbl
.size x86_native_shift,.-x86_native_shift
.section .note.GNU-stack,"",@progbits
