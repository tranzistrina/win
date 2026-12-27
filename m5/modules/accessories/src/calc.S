.include "common.inc"
.text
common_entry 192,168
callback_start
character:
mov ax,word ptr [bp+10]
call input
invalidate
jmp retzero
click:
/* Coordinate clipping, gaps are not buttons. Row 4 has wide zero/equal. */
mov ax,word ptr [bp+8]
sub ax,45
jc retzero
cmp ax,110
jae retzero
xor dx,dx
mov bx,22
div bx
cmp dx,20
jae retzero
mov si,ax
mov ax,word ptr [bp+6]
sub ax,8
jc retzero
cmp ax,174
jae retzero
cmp si,4
je bottom_click
xor dx,dx
mov bx,44
div bx
cmp dx,42
jae retzero
shl si,1
shl si,1
add si,ax
xor ax,ax
mov al,byte ptr [keymap+si]
jmp click_key
bottom_click:
cmp ax,86
jb bottom_zero
cmp ax,88
jb retzero
mov ax,'='
jmp click_key
bottom_zero:
mov ax,'0'
click_key:
call input
invalidate
jmp retzero
paintwin:
paint_begin
call format_value
/* The classic inset readout and outlined working buttons. */
rect 8,8,184,39
text_at 12,12,limit_text,22
mov ax,word ptr [disp_len]
mov bx,6
mul bx
mov bx,178
sub bx,ax
push word ptr [hdc]
push bx
push 25
farptr display
push word ptr [disp_len]
api 1033
/* Pending operator is shown at the left of the readout. */
cmp byte ptr [operator],0
je no_op
text_at 12,25,operator,1
no_op:
mov word ptr [draw_index],0
mov word ptr [draw_x],8
mov word ptr [draw_y],45
draw_grid:
mov si,word ptr [draw_index]
cmp si,16
jae draw_bottom
mov ax,word ptr [draw_x]
mov bx,ax
add bx,42
mov cx,word ptr [draw_y]
mov dx,cx
add dx,20
rect ax,cx,bx,dx
mov si,word ptr [draw_index]
mov bx,word ptr [draw_x]
add bx,18
mov dx,word ptr [draw_y]
add dx,7
/* Special labels for clear, sign and backspace. */
cmp si,1
je label_neg
cmp si,2
je label_back
push word ptr [hdc]
push bx
push dx
push ds
mov ax,offset keymap
add ax,si
push ax
push 1
api 1033
jmp advance
label_neg:
sub bx,6
text_at bx,dx,neg_text,3
jmp advance
label_back:
text_at bx,dx,back_text,1
advance:
inc word ptr [draw_index]
mov ax,word ptr [draw_index]
test ax,3
jz next_row
add word ptr [draw_x],44
jmp draw_grid
next_row:
mov word ptr [draw_x],8
add word ptr [draw_y],22
jmp draw_grid
draw_bottom:
rect 8,133,94,153
text_at 47,140,zero_text,1
rect 96,133,182,153
text_at 135,140,equal_text,1
text_at 10,157,hint_text,27
paint_end
callback_end

/* input AX is ASCII. ERR 1=overflow 2=divide by zero.
   All input and arithmetic are done by actual interpreted x86 instructions. */
input:
cmp al,13
jne not_enter
mov al,'='
not_enter:
cmp al,'c'
je clear
cmp al,'C'
je clear
cmp byte ptr [err],0
jne input_done
cmp al,'n'
je negate
cmp al,'N'
je negate
cmp al,'_'
je negate
cmp al,8
je backspace
cmp al,'B'
je backspace
cmp al,'='
je equals
cmp al,'+'
je operation
cmp al,'-'
je operation
cmp al,'*'
je operation
cmp al,'/'
je operation
cmp al,'0'
jb input_done
cmp al,'9'
ja input_done
sub al,'0'
xor ah,ah
mov si,ax
cmp byte ptr [entry],0
jne append_digit
mov word ptr [current],0
mov byte ptr [minus],0
mov byte ptr [entry],1
append_digit:
mov ax,word ptr [current]
test ax,ax
jns digit_positive
neg ax
digit_positive:
mov bx,10
mul bx
test dx,dx
jnz overflow
add ax,si
jc overflow
cmp byte ptr [minus],0
jne digit_negative
cmp ax,32767
ja overflow
jmp store_current
digit_negative:
cmp ax,32768
ja overflow
neg ax
store_current:
mov word ptr [current],ax
ret
clear:
mov word ptr [current],0
mov word ptr [accum],0
mov word ptr [operator],0       /* operator and entry are adjacent bytes */
mov word ptr [minus],0          /* minus and err */
ret
negate:
cmp byte ptr [entry],0
jne negate_current
cmp byte ptr [operator],0
jne negate_pending
cmp word ptr [current],0
jne negate_current
mov byte ptr [entry],1
jmp negate_current
negate_pending:
mov word ptr [current],0
mov byte ptr [entry],1
mov byte ptr [minus],1
ret
negate_current:
mov ax,word ptr [current]
neg ax
jo overflow
mov word ptr [current],ax
xor byte ptr [minus],1
ret
backspace:
cmp byte ptr [entry],0
je input_done
mov ax,word ptr [current]
cwd
mov bx,10
idiv bx
mov word ptr [current],ax
ret
operation:
mov byte ptr [next_op],al
cmp byte ptr [operator],0
je assign_operator
cmp byte ptr [entry],0
je replace_operator
call evaluate
cmp byte ptr [err],0
jne input_done
assign_operator:
mov ax,word ptr [current]
mov word ptr [accum],ax
replace_operator:
mov al,byte ptr [next_op]
mov byte ptr [operator],al
mov byte ptr [entry],0
ret
equals:
cmp byte ptr [operator],0
je input_done
cmp byte ptr [entry],0
je input_done
call evaluate
mov byte ptr [operator],0
mov byte ptr [entry],0
ret
evaluate:
mov ax,word ptr [accum]
mov bx,word ptr [current]
cmp byte ptr [operator],'+'
je add_values
cmp byte ptr [operator],'-'
je sub_values
cmp byte ptr [operator],'*'
je mul_values
cmp bx,0
je divzero
cmp ax,0x8000
jne divide
cmp bx,-1
je overflow
divide:
cwd
idiv bx
jmp result
add_values:
add ax,bx
jo overflow
jmp result
sub_values:
sub ax,bx
jo overflow
jmp result
mul_values:
imul bx
jo overflow
result:
mov word ptr [current],ax
mov byte ptr [minus],0
test ax,ax
jns input_done
mov byte ptr [minus],1
input_done: ret
overflow:
mov byte ptr [err],1
ret
divzero:
mov byte ptr [err],2
ret

/* Display formatting: bounded unsigned magnitude (handles INT16_MIN). */
format_value:
cmp byte ptr [err],1
jne check_div_error
mov si,offset err_over
mov cx,8
jmp error_text
check_div_error:
cmp byte ptr [err],2
jne normal_format
mov si,offset err_div
mov cx,11
error_text:
mov word ptr [disp_len],cx
mov di,offset display
copy_error:
mov al,byte ptr [si]
mov byte ptr [di],al
inc si
inc di
loop copy_error
mov byte ptr [di],0
ret
normal_format:
mov di,offset display+7
mov byte ptr [di],0
mov ax,word ptr [current]
test ax,ax
jns absolute_ready
neg ax
absolute_ready:
mov bx,10
digit_loop:
xor dx,dx
div bx
add dl,'0'
dec di
mov byte ptr [di],dl
test ax,ax
jnz digit_loop
cmp byte ptr [minus],0
je unsigned_text
dec di
mov byte ptr [di],'-'
unsigned_text:
mov si,di
mov cx,offset display+7
sub cx,si
mov word ptr [disp_len],cx
mov di,offset display
copy_digits:
mov al,byte ptr [si]
mov byte ptr [di],al
inc si
inc di
loop copy_digits
mov byte ptr [di],0
ret

.data
common_data
.global current,accum,operator,entry,minus,err,display,disp_len
current: .word 0
accum: .word 0
operator: .byte 0
entry: .byte 0
minus: .byte 0
err: .byte 0
next_op: .byte 0
.balign 2
disp_len: .word 1
display: .asciz "0"
.space 14
draw_index: .word 0
draw_x: .word 0
draw_y: .word 0
class_name: .asciz "inhCalc"
title: .asciz "Calculator"
limit_text: .asciz "INT16  -32768 .. 32767"
keymap: .ascii "CNB/789*456-123+00=="
neg_text: .ascii "+/-"
back_text: .ascii "<"
zero_text: .ascii "0"
equal_text: .ascii "="
hint_text: .ascii "C clear   N +/-   Enter =  "
err_over: .ascii "OVERFLOW"
err_div: .ascii "DIV BY ZERO"
