; GDXCD.COM: asks each CD drive of the CD extension for its device status, as MSCDEX does when it loads. That takes
; the drive's power on unit attention, which UDVD2 would otherwise give as "not ready" to the first program that asks.
; It then tells GDXTSR, if that is resident, that the extension is loaded
org 100h
    mov ax, 1500h
    xor bx, bx
    int 2Fh
    mov [request + 10h], cs
.d: or bx, bx
    jz .x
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
.x: mov ax, 0E800h
    int 2Fh
    mov ax, 4C00h
    int 21h
request db 1Ah, 0, 3
    times 0Eh - ($ - request) db 0
    dw control, 0, 5
    times 1Ah - ($ - request) db 0
control db 6
    dd 0
