; GDXENV.COM: moves the environment of the shell that runs it right after the shell, where MS-DOS keeps it. With no
; upper memory FreeCOM puts it at the top of conventional memory, and games that take memory up to 640 KB overwrite it
org 100h
    mov sp, stack_top
    mov bx, (stack_top - $$ + 10Fh) >> 4
    mov ah, 4Ah
    int 21h
    jc .x
    mov ax, [16h]
    mov [parent], ax
    mov es, ax
    mov ax, [es:2Ch]
    mov [old], ax
    mov dx, cs
    cmp ax, dx
    jbe .x
    cmp ax, 0A000h
    jae .x
    dec ax
    mov es, ax
    mov ax, [parent]
    cmp [es:1], ax
    jne .x
    mov ax, [es:3]
    mov [size], ax
    mov ax, 5800h
    int 21h
    mov [strategy], ax
    mov ax, 5801h
    xor bx, bx
    int 21h
    mov bx, [size]
    mov ah, 48h
    int 21h
    pushf
    push ax
    mov ax, 5801h
    mov bx, [strategy]
    int 21h
    pop ax
    popf
    jc .x
    mov es, ax
    cmp ax, [old]
    jb .m
    mov ah, 49h
    int 21h
    jmp .x
.m: mov [new], ax
    mov cx, [size]
    shl cx, 3
    xor si, si
    xor di, di
    cld
    push ds
    mov ds, [old]
    rep movsw
    pop ds
    mov ax, [new]
    dec ax
    mov es, ax
    mov ax, [parent]
    mov [es:1], ax
    mov ax, [old]
    dec ax
    mov si, 8
    mov di, 8
    mov cx, 4
    push ds
    mov ds, ax
    rep movsw
    pop ds
    mov es, [parent]
    mov ax, [new]
    mov [es:2Ch], ax
    mov es, [old]
    mov ah, 49h
    int 21h
.x: mov ax, 4C00h
    int 21h
parent dw 0
old dw 0
new dw 0
size dw 0
strategy dw 0
    align 2
    times 64 db 0
stack_top:
