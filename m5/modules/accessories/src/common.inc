/* Original native-to-guest Win16 helper macros. Actual ordinal relocations
   are emitted by make_apps.py. Order of arguments is Win16 Pascal. */
.intel_syntax noprefix
.code16
.macro api number
.byte 0x9a
.word 0xffff,0xe000+\number
.endm
.macro farptr addr
push ds
push offset \addr
.endm
.macro rect x1,y1,x2,y2
push word ptr [hdc]
push \x1
push \y1
push \x2
push \y2
api 1027
.endm
.macro text_at x,y,addr,n
push word ptr [hdc]
push \x
push \y
farptr \addr
push \n
api 1033
.endm
.macro invalidate
push word ptr [hwnd]
push 0
push 0
push 0
api 125
.endm
.macro common_entry width,height
.global _start
_start:
mov word ptr [wclass+2], offset wndproc
mov ax,cs
mov word ptr [wclass+4],ax
mov word ptr [wclass+22],offset class_name
mov ax,ds
mov word ptr [wclass+24],ax
mov word ptr [wclass+16],16
/* Icon and arrow cursor are actual runtime resource/lookups. */
push 0
push 0
push 101
api 174
mov word ptr [wclass+12],ax
push 0
push 0
push 32512
api 173
mov word ptr [wclass+14],ax
farptr wclass
api 57
test ax,ax
jz entry_fail
push 0
push ax
farptr title
push 0x10c8                   /* visible + caption + system menu */
push 0
push 7
push 7
push \width
push \height
push 0
push 0
push 0
push 0
push 0
api 41
test ax,ax
jz entry_fail
mov word ptr [hwnd],ax
msg_loop:
farptr msg
push 0
push 0
push 0
api 108
test ax,ax
jz app_exit
js entry_fail
farptr msg
api 113
farptr msg
api 114
jmp msg_loop
app_exit:
mov ax,word ptr [msg+4]
mov ah,0x4c
int 0x21
entry_fail:
mov ax,0x4c01
int 0x21
.endm
.macro callback_start
wndproc:
push bp
mov bp,sp
push bx
push cx
push si
push di
push es
mov ax,word ptr [bp+12]
cmp ax,15
je paintwin
cmp ax,2
je destroyed
cmp ax,16
je closewin
cmp ax,0x102
je character
cmp ax,0x201
je click
.ifdef USE_TIMER
cmp ax,0x113
je timer
.endif
jmp defaultproc
.endm
.macro callback_end
closewin:
push word ptr [bp+14]
api 53
jmp retzero
destroyed:
push 0
api 6
jmp retzero
defaultproc:
push word ptr [bp+14]
push word ptr [bp+12]
push word ptr [bp+10]
push word ptr [bp+8]
push word ptr [bp+6]
api 107
jmp returnmsg
retzero:
xor ax,ax
xor dx,dx
returnmsg:
pop es
pop di
pop si
pop cx
pop bx
pop bp
lret 10
.endm
.macro paint_begin
push word ptr [bp+14]
farptr paint
api 39
mov word ptr [hdc],ax
test ax,ax
jz retzero
.endm
.macro paint_end
push word ptr [bp+14]
farptr paint
api 40
jmp retzero
.endm
.macro common_data
.balign 2
hwnd: .word 0
hdc: .word 0
wclass: .space 26
msg: .space 18
paint: .space 32
.endm
