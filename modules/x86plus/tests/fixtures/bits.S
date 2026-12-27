/* Original Win16 demo. GNU as, AT&T syntax; all addressing and registers in
   this section are 16-bit. No BIOS/DOS services except the app runtime's exit. */
        .code16
        .text
        .globl _start
_start:
        movw $0x24,%bx                 /* middle of a 3-word bit string */
        movw $-1,%si
        btsw %si,(%bx)                 /* bit 15 in the word BEFORE base */
        jc .Lbit_error
        btw %si,(%bx)
        jnc .Lbit_error
        movw $17,%si
        btsw %si,(%bx)                 /* bit 1 in the word AFTER base */
        jc .Lbit_error
        btcw $3,(%bx)
        jc .Lbit_error
        btrw $3,(%bx)
        jnc .Lbit_error
        bsfw -2(%bx),%di
        jz .Lscan_error
        cmpw $15,%di
        jne .Lscan_error
        bsrw 2(%bx),%di
        cmpw $1,%di
        jne .Lscan_error
        bsfw (%bx),%di                /* zero input: only ZF is meaningful */
        jnz .Lscan_error
        movw $0xa38d,%dx
        movw $0x9c72,%ax
        shldw $4,%dx,%ax
        cmpw $0xc72a,%ax
        jne .Lshift_error
        movw %ax,0x28
        movb $4,%cl
        shrdw %cl,%dx,%ax
        cmpw $0xdc72,%ax
        jne .Lshift_error
        movw %ax,0x2a
        /* NE binder patches the 16:16 operand to KERNEL.GetVersion (Pascal). */
        .byte 0x9a
        .word 0xffff,0
        movw %ax,0x2c
        movw %dx,0x2e
        movw $0x4c49,%ax               /* exit 73 */
        int $0x21
.Lbit_error:
        movw $0x4c01,%ax
        int $0x21
.Lscan_error:
        movw $0x4c02,%ax
        int $0x21
.Lshift_error:
        movw $0x4c03,%ax
        int $0x21
