/* Original Win16 NE text editor. No host editing state or injected handles. */
.intel_syntax noprefix
.code16
.text
.global _start
.equ HWND,0
.equ LEN,2
.equ FH,4
.equ SAVED,6
.equ CLASS,0x20
.equ MSG,0x40
.equ PAINT,0x60
.equ CN,0x90
.equ TITLE,0xa0
.equ PATH,0xc0
.equ TEXT,0x100
.macro api number
.byte 0x9a
.word 0xffff,0xe000+\number
.endm
.macro farptr addr
push ds
push \addr
.endm
_start:
mov word ptr [CLASS+2],offset wnd
mov ax,cs
mov word ptr [CLASS+4],ax
mov word ptr [CLASS+16],6   /* COLOR_WINDOW+1 */
mov word ptr [CLASS+18],101 /* real resource menu */
mov word ptr [CLASS+22],CN
mov ax,ds
mov word ptr [CLASS+24],ax
farptr CLASS
api 57
push 0
push ax
farptr TITLE
push 0x1000
push 0
push 4
push 4
push 210
push 84
push 0
push 0
push 0
push 0
push 0
api 41
mov word ptr [HWND],ax
test ax,ax
jz fail
loop_msg:
farptr MSG
push 0
push 0
push 0
api 108
test ax,ax
jz done
farptr MSG
api 113
farptr MSG
api 114
jmp loop_msg
done:
mov ax,0x4c00
int 0x21
fail:
mov ax,0x4c01
int 0x21
wnd:
push bp
mov bp,sp
push bx
push si
push di
mov ax,word ptr [bp+12]
cmp ax,0x0102
je onchar
cmp ax,15
je paint
cmp ax,0x111
je command
cmp ax,2
je destroy
jmp def
onchar:
mov ax,word ptr [bp+10]
mov bx,word ptr [LEN]
cmp ax,8
je backspace
cmp ax,32
jb ret0
cmp ax,126
ja ret0
cmp bx,32
jae ret0
mov byte ptr [bx+TEXT],al
inc word ptr [LEN]
jmp redraw
backspace:
test bx,bx
jz ret0
dec word ptr [LEN]
redraw:
push word ptr [HWND]
push 0
push 0
push 1
api 125
jmp ret0
paint:
push word ptr [HWND]
farptr PAINT
api 39
push ax
push 6
push 8
farptr TEXT
push word ptr [LEN]
api 1033
push word ptr [HWND]
farptr PAINT
api 40
jmp ret0
command:
mov ax,word ptr [bp+10]
cmp ax,1001
je save
cmp ax,1002
jne def
push word ptr [HWND]
api 53
jmp ret0
save:
farptr PATH
push 0
api 2083
cmp ax,0xffff
je ret0
mov word ptr [FH],ax
push ax
farptr TEXT
push word ptr [LEN]
api 2086
mov word ptr [SAVED],ax
push word ptr [FH]
api 2081
jmp ret0
destroy:
push 0
api 6
jmp ret0
def:
push word ptr [bp+14]
push word ptr [bp+12]
push word ptr [bp+10]
push word ptr [bp+8]
push word ptr [bp+6]
api 107
jmp out
ret0:
xor ax,ax
xor dx,dx
out:
pop di
pop si
pop bx
pop bp
lret 10
