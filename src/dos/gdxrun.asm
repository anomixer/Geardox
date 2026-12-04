; GDXRUN.COM: exits with the byte of fw_cfg file opt/geardox/target as ERRORLEVEL, 0 game, 1 setup, 2 prompt
; With no fw_cfg or no such file it exits with 0
; First it asks each CD drive for its status, which takes the drive's power on unit attention before the game's request
org 100h
    mov ax, 1500h
    xor bx, bx
    int 2Fh
    mov [request + 10h], cs
.d: or bx, bx
    jz .r
    push bx
    push cx
    mov word [request + 3], 0
    mov ax, 1510h
    mov bx, request
    int 2Fh
    pop cx
    pop bx
    inc cx
    dec bx
    jmp .d
.r: cld
    mov dx, 510h
    xor ax, ax
    out dx, ax
    inc dx
    mov si, signature
    mov cx, 4
.s: in al, dx
    cmp al, [si]
    jne .none
    inc si
    loop .s
    dec dx
    mov ax, 19h
    out dx, ax
    inc dx
    in al, dx
    in al, dx
    in al, dx
    mov ch, al
    in al, dx
    mov cl, al
    jcxz .none
.e: push cx
    in al, dx
    in al, dx
    in al, dx
    in al, dx
    in al, dx
    mov bh, al
    in al, dx
    mov bl, al
    in al, dx
    in al, dx
    mov si, file
    mov cx, 56
    xor ah, ah
.n: in al, dx
    cmp al, [si]
    je .c
    mov ah, 1
.c: inc si
    loop .n
    pop cx
    or ah, ah
    jz .f
    loop .e
.none:
    xor al, al
    jmp .x
.f: dec dx
    mov ax, bx
    out dx, ax
    inc dx
    in al, dx
.x: mov ah, 4Ch
    int 21h
signature db 'QEMU'
file db 'opt/geardox/target'
    times 56 - ($ - file) db 0
request db 1Ah, 0, 3
    times 0Eh - ($ - request) db 0
    dw control, 0, 5
    times 1Ah - ($ - request) db 0
control db 6
    dd 0
