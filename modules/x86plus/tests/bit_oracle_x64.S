/* System V AMD64, Linux test ONLY. Execute actual word-sized instructions.
   Return low word result; next word is RFLAGS. No guest code calls these. */
.text
.global xplus_native
.type xplus_native,@function
xplus_native:
    lea .Lops(%rip),%r11
    movslq (%r11,%rdi,4),%r10
    add %r11,%r10
    movzwl %si,%eax
    andl $0x8d5,%r8d       /* arithmetic flags only: never change DF, TF or IOPL */
    orl $2,%r8d
    pushq %r8
    popfq
    jmp *%r10
.Lbt:   btw %dx,%ax; jmp .Lflags
.Lbts:  btsw %dx,%ax; jmp .Lflags
.Lbtr:  btrw %dx,%ax; jmp .Lflags
.Lbtc:  btcw %dx,%ax; jmp .Lflags
.Lbsf:  bsfw %dx,%ax; jmp .Lflags
.Lbsr:  bsrw %dx,%ax; jmp .Lflags
.Lshl:  shldw %cl,%dx,%ax; jmp .Lflags
.Lshr:  shrdw %cl,%dx,%ax
.Lflags:
    pushfq
    popq %r9
    shll $16,%r9d
    movzwl %ax,%eax
    orl %r9d,%eax
    ret
.balign 4
.Lops:
    .long .Lbt-.Lops,.Lbts-.Lops,.Lbtr-.Lops,.Lbtc-.Lops
    .long .Lbsf-.Lops,.Lbsr-.Lops,.Lshl-.Lops,.Lshr-.Lops
.size xplus_native,.-xplus_native
.global xplus_mem_native
.type xplus_mem_native,@function
/* For modes 0..3 index is a signed WORD in DX; 4..7 use an intentionally
   high immediate 0xf1 in the machine encoding (same as bit 1). */
xplus_mem_native:
    lea .Lmemops(%rip),%r11
    movslq (%r11,%rdi,4),%r10
    add %r11,%r10
    jmp *%r10
.Lm0: btw  %dx,(%rsi); jmp .Lmc
.Lm1: btsw %dx,(%rsi); jmp .Lmc
.Lm2: btrw %dx,(%rsi); jmp .Lmc
.Lm3: btcw %dx,(%rsi); jmp .Lmc
.Lm4: btw  $0xf1,(%rsi); jmp .Lmc
.Lm5: btsw $0xf1,(%rsi); jmp .Lmc
.Lm6: btrw $0xf1,(%rsi); jmp .Lmc
.Lm7: btcw $0xf1,(%rsi)
.Lmc:
    setc %al
    movzbl %al,%eax
    ret
.balign 4
.Lmemops:
    .long .Lm0-.Lmemops,.Lm1-.Lmemops,.Lm2-.Lmemops,.Lm3-.Lmemops
    .long .Lm4-.Lmemops,.Lm5-.Lmemops,.Lm6-.Lmemops,.Lm7-.Lmemops
.size xplus_mem_native,.-xplus_mem_native
.section .note.GNU-stack,"",@progbits
