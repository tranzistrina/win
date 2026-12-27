.set USE_TIMER,1
.include "common.inc"
.text
common_entry 204,91
callback_start
character:
mov ax,word ptr [bp+10]
cmp al,' '
je toggle
cmp al,'s'
je toggle
cmp al,'S'
je toggle
cmp al,'r'
je reset
cmp al,'R'
je reset
jmp retzero
click:
mov ax,word ptr [bp+8]
cmp ax,61
jb retzero
cmp ax,82
jae retzero
mov ax,word ptr [bp+6]
cmp ax,8
jb retzero
cmp ax,102
jb toggle
cmp ax,106
jb retzero
cmp ax,196
jb reset
jmp retzero
timer:
cmp word ptr [bp+10],1
jne retzero
cmp byte ptr [running],0
je retzero
call tick_update
invalidate
jmp retzero
toggle:
cmp byte ptr [running],0
je begin_run
call tick_update
mov byte ptr [running],0
call cancel_timer
invalidate
jmp retzero
begin_run:
cmp byte ptr [capped],0
jne retzero
/* Let the true guest runtime schedule a coalesced WM_TIMER every 250ms.
   NULL TimerProc selects normal window-message delivery. */
push word ptr [hwnd]
push 1
push 250
push 0
push 0
api 10
test ax,ax
jnz timer_ok
mov byte ptr [timer_failed],1
invalidate
jmp retzero
timer_ok:
mov byte ptr [timer_failed],0
api 13
mov word ptr [last_ms],ax
mov word ptr [last_ms+2],dx
mov byte ptr [running],1
invalidate
jmp retzero
reset:
mov word ptr [elapsed],0
mov word ptr [elapsed+2],0
mov byte ptr [capped],0
mov byte ptr [timer_failed],0
cmp byte ptr [running],0
je reset_redraw
api 13
mov word ptr [last_ms],ax
mov word ptr [last_ms+2],dx
reset_redraw:
invalidate
jmp retzero
paintwin:
paint_begin
cmp byte ptr [running],0
je paint_format
call tick_update
paint_format:
call format_elapsed
rect 8,8,196,54
text_at 13,12,title_text,19
text_at 74,27,display,9
cmp byte ptr [timer_failed],0
jne text_failed
cmp byte ptr [capped],0
jne text_cap
cmp byte ptr [running],0
jne text_running
text_at 12,42,paused_text,6
jmp buttons
text_running:
text_at 12,42,running_text,7
jmp buttons
text_failed:
text_at 12,42,timer_fail_text,8
jmp buttons
text_cap:
text_at 12,42,cap_text,12
buttons:
rect 8,61,102,82
cmp byte ptr [running],0
jne pause_btn
text_at 40,68,start_text,5
jmp reset_btn
pause_btn:
text_at 40,68,pause_text,5
reset_btn:
rect 106,61,196,82
text_at 137,68,reset_text,5
paint_end
callback_end

cancel_timer:
push word ptr [hwnd]
push 1
api 12
ret

/* Unsigned 32-bit modular delta works across GetTickCount wrap.
   Limit at 99:59.999 to keep normal 16-bit DIV quotient bounded. */
tick_update:
api 13
mov bx,ax
mov cx,dx
sub ax,word ptr [last_ms]
sbb dx,word ptr [last_ms+2]
mov word ptr [last_ms],bx
mov word ptr [last_ms+2],cx
add word ptr [elapsed],ax
adc word ptr [elapsed+2],dx
jc cap
cmp word ptr [elapsed+2],0x005b
ja cap
jb tick_done
cmp word ptr [elapsed],0x8d7f
jbe tick_done
cap:
mov word ptr [elapsed+2],0x005b
mov word ptr [elapsed],0x8d7f
mov byte ptr [running],0
mov byte ptr [capped],1
call cancel_timer
tick_done: ret

format_elapsed:
mov ax,word ptr [elapsed]
mov dx,word ptr [elapsed+2]
mov bx,1000
div bx
push dx                     /* ms remainder */
xor dx,dx
mov bx,60
div bx                     /* ax=min, dx=seconds */
mov si,dx
xor dx,dx
mov bx,10
div bx
add al,'0'
add dl,'0'
mov byte ptr [display],al
mov byte ptr [display+1],dl
mov ax,si
xor dx,dx
div bx
add al,'0'
add dl,'0'
mov byte ptr [display+3],al
mov byte ptr [display+4],dl
pop ax
xor dx,dx
mov bx,100
div bx
add al,'0'
mov byte ptr [display+6],al
mov ax,dx
xor dx,dx
mov bx,10
div bx
add al,'0'
add dl,'0'
mov byte ptr [display+7],al
mov byte ptr [display+8],dl
ret

.data
common_data
.global elapsed,last_ms,running,capped,display
elapsed: .long 0
last_ms: .long 0
running: .byte 0
capped: .byte 0
timer_failed: .byte 0
display: .asciz "00:00.000"
class_name: .asciz "inhStopwatch"
title: .asciz "Clock - Stopwatch"
title_text: .ascii "MONOTONIC STOPWATCH"
timer_fail_text: .ascii "NO TIMER"
paused_text: .ascii "PAUSED"
running_text: .ascii "RUNNING"
cap_text: .ascii "LIMIT: RESET"
start_text: .ascii "Start"
pause_text: .ascii "Pause"
reset_text: .ascii "Reset"
