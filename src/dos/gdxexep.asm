; GDXEXEP.COM: stays resident on FreeDOS so that programs packed by early EXEPACK run when INT 21h AX=4B01h or 4B03h
; loads them below 64 KB. Their unpacker needs the address wrap at 1 MB, and FreeDOS turns A20 off only for AX=4B00h,
; so the unpacker's first instruction becomes a call here that turns A20 off through XMS, as FreeDOS does for 4B00h
org 100h
    jmp install

old21 dd 0
xms dd 0
block dd 0
load_segment dw 0
function db 0
header times 18h db 0

int21:
    cmp ax, 4B01h
    je .load
    cmp ax, 4B03h
    je .load
    jmp far [cs:old21]
.load:
    mov [cs:function], al
    mov [cs:block], bx
    mov [cs:block + 2], es
    cmp al, 3
    jne .call
    pusha
    push ds
    push es
    call read_header
    pop es
    pop ds
    popa
.call:
    push bp
    mov bp, sp
    push word [bp + 6]
    mov bp, [bp]
    call far [cs:old21]
    pop bp
    jc .x
    pushf
    pusha
    push ds
    push es
    call patch
    pop es
    pop ds
    popa
    popf
.x: retf 2

read_header:
    mov ax, [es:bx]
    mov [cs:load_segment], ax
    mov word [cs:header], 0
    mov ax, 3D00h
    int 21h
    jc .x
    mov bx, ax
    push cs
    pop ds
    mov dx, header
    mov cx, 18h
    mov ah, 3Fh
    int 21h
    jc .bad
    cmp ax, 18h
    je .close
.bad:
    mov word [header], 0
.close:
    mov ah, 3Eh
    int 21h
.x: ret

patch:
    les bx, [cs:block]
    cmp byte [cs:function], 1
    jne .overlay
    mov di, [es:bx + 12h]
    mov es, [es:bx + 14h]
    jmp .check
.overlay:
    push cs
    pop ds
    mov ax, [header]
    cmp ax, 'MZ'
    je .exe
    cmp ax, 'ZM'
    jne .x
.exe:
    mov di, [header + 14h]
    mov ax, [header + 16h]
    add ax, [load_segment]
    mov es, ax
.check:
    cmp di, 10h
    je .stub
    cmp di, 12h
    jne .x
.stub:
    cmp word [es:di - 2], 'RB'
    jne .x
    cmp dword [es:di], 1005C08Ch
    jne .x
    cmp byte [es:di + 4], 0
    jne .x
    lea si, [di + 5]
    mov cx, 80h
.find:
    cmp dword [es:si], 0DA8ED02Bh
    je .patch
    inc si
    loop .find
    ret
.patch:
    mov byte [es:di], 9Ah
    mov word [es:di + 1], fix
    mov [es:di + 3], cs
.x: ret

fix:
    push bx
    mov ah, 6
    call far [cs:xms]
    pop bx
    mov ax, es
    add ax, 10h
    retf

install:
    mov ax, 4300h
    int 2Fh
    cmp al, 80h
    jne .x
    mov ax, 4310h
    int 2Fh
    mov [xms], bx
    mov [xms + 2], es
    mov ax, 3521h
    int 21h
    mov [old21], bx
    mov [old21 + 2], es
    mov dx, int21
    mov ax, 2521h
    int 21h
    mov es, [2Ch]
    mov ah, 49h
    int 21h
    mov word [2Ch], 0
    mov dx, (install - $$ + 10Fh) >> 4
    mov ax, 3100h
    int 21h
.x: mov ax, 4C00h
    int 21h
