/* Original Win16 arithmetic smoke: packed and unpacked decimal digits. */
.code16
.text
.globl _start
_start:
    movw $0x0099,%ax
    addb $1,%al
    daa
    jnc fail
    cmpw $0,%ax
    jne fail
    movb $0x25,%al
    subb $0x47,%al
    das
    jnc fail
    cmpb $0x78,%al
    jne fail
    movw %ax,0x20

    movw $8,%ax
    addb $7,%al
    aaa
    jnc fail
    cmpw $0x0105,%ax
    jne fail
    movw %ax,0x22
    movw $5,%ax
    subb $9,%al
    aas
    jnc fail
    cmpw $0xff06,%ax
    jne fail
    movw %ax,0x24

    movw $7,%ax
    movb $8,%bl
    mulb %bl
    aam
    cmpw $0x0506,%ax
    jne fail
    movw %ax,0x26
    pushw %ax
    orw $0x3030,%ax
    xchgb %ah,%al
    movw %ax,0x28  /* ASCII 56 */
    popw %ax
    aad
    cmpw $0x38,%ax
    jne fail
    movw %ax,0x2a
    /* Actual Win16 import thunk via relocated far call. */
    .byte 0x9a
    .word 0xffff,0
    movw %ax,0x2c
    movw %dx,0x2e
    movw $0x4c4a,%ax
    int $0x21
fail:
    movw $0x4c01,%ax
    int $0x21
