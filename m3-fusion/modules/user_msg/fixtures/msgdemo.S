/* Original Win16 NE application, GNU as i386 .code16.
 * All API arguments are pushed in Pascal source order; NE packs symbolic
 * FAR calls (ref ID below) as standard import-by-ordinal relocations. */
.intel_syntax noprefix
.code16
.text
.global _start
.equ MODE,0
.equ ATOM,2
.equ HWND,4
.equ N_NC,6
.equ N_CREATE,8
.equ N_PAINT,10
.equ N_DESTROY,12
.equ N_FINAL,14
.equ LASTCHAR,16
.equ N_USER,18
.equ SENT_LO,20
.equ SENT_HI,22
.equ WIDTH,24
.equ PARAM,26
.equ LAST_WP,28
.equ LAST_HI,30
.equ PEEK1,32
.equ PEEK2,34
.equ END_OK,36
.equ N_KEYS,38
.equ QUITCODE,40
.equ N_CLOSE,42
.equ CLASS,0x40
.equ MSG,0x60
.equ PAINT,0x80
.equ CN,0xb0
.equ TITLE,0xc0
.equ PAYLOAD,0xe0
.macro api number
.byte 0x9a
.word 0xffff,0xe000+\number
.endm
.macro farptr addr
push ds
push \addr
.endm
.macro post number
push word ptr [HWND]
push \number
push 0x3456
push 0x789a
push 0xbcde
api 110
.endm
.macro peek remove
farptr MSG
push word ptr [HWND]
push 0x404
push 0x404
push \remove
api 109
.endm
_start:
mov word ptr [CLASS+2], offset wndproc
mov ax,cs
cmp word ptr [MODE],2
jne have_proc
mov ax,ds                    /* negative: writable data is not executable */
have_proc:
mov word ptr [CLASS+4],ax
mov word ptr [CLASS+22],CN
mov ax,ds
mov word ptr [CLASS+24],ax
push ds
cmp word ptr [MODE],1
je broken_wc
push CLASS
jmp reg_call
broken_wc: push 0xfffe
reg_call: api 57
mov word ptr [ATOM],ax
/* CreateWindow(MAKEINTATOM(atom), title, WS_VISIBLE, 3, 5, 18, 12, 0,0,0,&payload) */
push 0
push ax
farptr TITLE
push 0x1000
push 0
push 3
push 5
push 18
push 12
push 0
push 0
push 0
farptr PAYLOAD
api 41
mov word ptr [HWND],ax
test ax,ax
jnz created
mov ax,0x4c21
int 0x21
created:
cmp word ptr [MODE],3
jne good_msg
farptr 0xfffd
push 0
push 0
push 0
api 108
good_msg:
push word ptr [HWND]
push 0x401
push 0
push 0
push 0
api 111
mov word ptr [SENT_LO],ax
mov word ptr [SENT_HI],dx
post 0x403
post 0x404
peek 0
mov word ptr [PEEK1],ax
peek 1
mov word ptr [PEEK2],ax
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
mov ax,word ptr [MSG+4]
mov word ptr [QUITCODE],ax
mov ah,0x4c
int 0x21

/* FAR PASCAL LRESULT WndProc(HWND,UINT,WPARAM,LPARAM) */
wndproc:
push bp
mov bp,sp
mov ax,word ptr [bp+12]
cmp ax,129
je nonclient
cmp ax,1
je oncreate
cmp ax,15
je paintwin
cmp ax,2
je destroyed
cmp ax,130
je finalmsg
cmp ax,0x401
je nested
cmp ax,0x402
je inner
cmp ax,0x403
je custom
cmp ax,0x100
je key
cmp ax,0x102
je character
cmp ax,16
je closewin
jmp defaultproc
nonclient:
inc word ptr [N_NC]
cmp word ptr [MODE],4
je zero_return
cmp word ptr [MODE],5
jne defaultproc
mov ax,1
xor dx,dx
pop bp
lret 8                         /* wrong callee-clean count; must trap */
oncreate:
inc word ptr [N_CREATE]
cmp word ptr [MODE],6
jne inspect_create
mov ax,0xffff
mov dx,ax
jmp retproc
inspect_create:
les bx,dword ptr [bp+6]        /* LP(CREATESTRUCT16) */
mov ax,word ptr es:[bx+12]     /* CREATESTRUCT.cx */
mov word ptr [WIDTH],ax
les bx,dword ptr es:[bx]       /* lpCreateParams is not replaced by a host pointer */
mov ax,word ptr es:[bx]
mov word ptr [PARAM],ax
jmp zero_return
paintwin:
inc word ptr [N_PAINT]
push word ptr [bp+14]
farptr PAINT
api 39
push ax
push 2
push 1
push 16
push 11
api 1027                       /* GDI.Rectangle: actual client outline */
push word ptr [PAINT]
push 3
push 6
api 1020                       /* GDI.MoveTo */
push word ptr [PAINT]
push 7
push 9
api 1019                       /* GDI.LineTo (short arm of check) */
push word ptr [PAINT]
push 14
push 3
api 1019                       /* long arm */
push word ptr [PAINT]
push 1
push 2
push 0x0011
push 0x2233
api 1031                       /* GDI.SetPixel */
push word ptr [bp+14]
farptr PAINT
api 40
mov word ptr [END_OK],ax
jmp zero_return
nested:
push word ptr [bp+14]
push 0x402
push 0
push 0
push 0
api 111
jmp retproc
inner:
mov dx,0xc0de
mov ax,0xbeef
jmp retproc
custom:
inc word ptr [N_USER]
mov ax,word ptr [bp+10]
mov word ptr [LAST_WP],ax
mov ax,word ptr [bp+8]
mov word ptr [LAST_HI],ax
jmp zero_return
key:
inc word ptr [N_KEYS]
jmp zero_return
character:
mov ax,word ptr [bp+10]
mov word ptr [LASTCHAR],ax
post 16
jmp zero_return
closewin:
inc word ptr [N_CLOSE]
push word ptr [bp+14]
api 53
jmp zero_return
destroyed:
inc word ptr [N_DESTROY]
push 77
api 6
jmp zero_return
finalmsg:
inc word ptr [N_FINAL]
jmp zero_return
defaultproc:
push word ptr [bp+14]
push word ptr [bp+12]
push word ptr [bp+10]
push word ptr [bp+8]
push word ptr [bp+6]
api 107
jmp retproc
zero_return:
xor ax,ax
xor dx,dx
retproc:
pop bp
lret 10
