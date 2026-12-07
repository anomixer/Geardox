; GDXTSR.COM: stays resident on FreeDOS and does what programs expect from MS-DOS. Programs packed by early EXEPACK run
; when INT 21h AX=4B01h or 4B03h loads them below 64 KB: their unpacker needs the address wrap at 1 MB, and FreeDOS turns
; A20 off only for AX=4B00h, so the unpacker's first instruction becomes a call here that turns A20 off through XMS, as
; FreeDOS does for 4B00h. A CD's volume label of exactly eight characters gets the dot after them that MS-DOS gives it.
; EXE programs copy the shell's CP/M CALL 5 address at PSP offset 5, which FreeDOS leaves at 0000:00C0, so the size of
; the first segment at offset 6 reads 00C0h; the shell's PSPs get MS-DOS's F01D:FEF0, which also reaches 000C0h.
; The CD extension SHSUCDX gives INT 2Fh AX=150Fh only the disc's own directory record: with the copy flag (CH bit 0)
; set it fails with error 1. GDXTSR loads before the extension, so GDXCD, which runs right after it, calls INT 2Fh
; AX=0E800h and GDXTSR moves its INT 2Fh handler in front, to turn that record into MSCDEX's canonical one, system use
; bytes included (RBIL tables 02628 and 02629). SHSUCDX /U unloads only while INT 2Fh points at it, so when SHSUCDX asks
; for that vector GDXTSR takes its handler out of the way first. If SHSUCDX exits with the vector still there, the
; unload failed and the handler goes back in front; otherwise the next AX=0E800h call puts it back
org 100h
    jmp install

old21 dd 0
old2f dd 0
next2f dd 0
away dd 0
xms dd 0
block dd 0
load_segment dw 0
function db 0
header times 18h db 0

int21:
    cmp ah, 4Eh
    je .label
    cmp ax, 4B01h
    je .load
    cmp ax, 4B03h
    je .load
    cmp ax, 352Fh
    jne .exit
    call unhook
.exit:
    cmp ah, 4Ch
    jne .pass
    call back
.pass:
    jmp far [cs:old21]
.label:
    test cl, 8
    jz .pass
    mov [cs:function], ah
    jmp .call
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

int2f:
    cmp ax, 0E800h
    jne .pass
    push bx
    push es
    push ds
    push dx
    cmp word [cs:next2f + 2], 0
    jne .x
    mov ax, 352Fh
    int 21h
    mov ax, es
    mov dx, cs
    cmp ax, dx
    je .x
    mov [cs:next2f], bx
    mov [cs:next2f + 2], es
    mov ds, dx
    mov dx, front2f
    mov ax, 252Fh
    int 21h
.x: pop dx
    pop ds
    pop es
    pop bx
    mov al, 0FFh
    iret
.pass:
    jmp far [cs:old2f]

front2f:
    cmp ax, 150Fh
    jne .pass
    test ch, 1
    jz .pass
    cmp cl, 0FEh
    jae .pass
    push cx
    push bp
    mov bp, sp
    push word [bp + 8]
    mov bp, [bp]
    and ch, 0FEh
    call far [cs:next2f]
    pop bp
    pop cx
    jc .x
    pushf
    pusha
    push ds
    push es
    call canonical
    pop es
    pop ds
    popa
    popf
.x: retf 2
.pass:
    jmp far [cs:next2f]

unhook:
    cmp word [cs:next2f + 2], 0
    je .x
    push ax
    push bx
    push dx
    push ds
    push es
    xor ax, ax
    mov es, ax
    cmp word [es:0BCh], front2f
    jne .done
    mov ax, cs
    cmp [es:0BEh], ax
    jne .done
    mov ah, 62h
    pushf
    call far [cs:old21]
    dec bx
    mov es, bx
    cmp dword [es:8], 'SHSU'
    jne .done
    cmp dword [es:0Ch], 'CDX'
    jne .done
    lds dx, [cs:next2f]
    mov ax, 252Fh
    pushf
    call far [cs:old21]
    mov ax, [cs:next2f]
    mov [cs:away], ax
    mov ax, [cs:next2f + 2]
    mov [cs:away + 2], ax
    mov word [cs:next2f + 2], 0
.done:
    pop es
    pop ds
    pop dx
    pop bx
    pop ax
.x: ret

back:
    cmp word [cs:away + 2], 0
    je .x
    push ax
    push dx
    push ds
    push es
    xor ax, ax
    mov es, ax
    mov ax, [cs:away]
    cmp [es:0BCh], ax
    jne .done
    mov ax, [cs:away + 2]
    cmp [es:0BEh], ax
    jne .done
    mov [cs:next2f + 2], ax
    mov ax, [cs:away]
    mov [cs:next2f], ax
    push cs
    pop ds
    mov dx, front2f
    mov ax, 252Fh
    pushf
    call far [cs:old21]
.done:
    mov word [cs:away + 2], 0
    pop es
    pop ds
    pop dx
    pop ax
.x: ret

canonical:
    mov dx, ax
    mov ds, si
    mov es, si
    mov bx, di
    cld
    mov al, [bx + 20h]
    mov ah, 0
    mov bp, ax
    add bp, 21h
    test al, 1
    jnz .pad
    inc bp
.pad:
    mov al, [bx]
    sub ax, bp
    jnc .length
    xor ax, ax
.length:
    cmp ax, 0DCh
    jbe .system
    mov ax, 0DCh
.system:
    push bp
    push ax
    lea si, [bx + 1]
    mov cx, 5
    rep movsb
    mov ax, 800h
    stosw
    lea si, [bx + 0Ah]
    movsw
    movsw
    lea si, [bx + 12h]
    test dx, dx
    jnz .iso
    mov cx, 6
    rep movsb
    xor al, al
    stosb
    movsb
    inc si
    movsw
    movsw
    jmp .name
.iso:
    mov cx, 6
    rep movsw
.name:
    inc si
    inc si
    lodsb
    cmp al, 25h
    jbe .copy
    mov al, 25h
.copy:
    stosb
    mov cl, al
    xor ch, ch
    rep movsb
    mov byte [di], 0
    pop cx
    pop si
    push cx
    add si, bx
    lea di, [bx + 41h]
    cmp si, di
    jae .move
    add si, cx
    dec si
    add di, cx
    dec di
    std
.move:
    rep movsb
    cld
    lea di, [bx + 18h]
    mov cl, [bx + 17h]
    xor dx, dx
    mov al, ';'
    repne scasb
    jne .done
    mov byte [di - 1], 0
    lea ax, [di - 19h]
    sub ax, bx
    mov [bx + 17h], al
.digit:
    jcxz .done
    movzx ax, byte [di]
    sub al, '0'
    imul dx, dx, 10
    add dx, ax
    inc di
    loop .digit
.done:
    mov [bx + 3Eh], dx
    pop ax
    mov [bx + 40h], al
    ret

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
    cmp byte [cs:function], 4Eh
    je dot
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
    mov ax, [es:di - 2]
    cmp ax, 'RB'
    je .code
    test ax, ax
    jnz .x
.code:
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

dot:
    mov ah, 2Fh
    int 21h
    test byte [es:bx], 80h
    jz .x
    test byte [es:bx + 15h], 8
    jz .x
    lea di, [bx + 1Eh]
    mov cx, 8
.scan:
    mov al, [es:di]
    or al, al
    jz .x
    cmp al, '.'
    je .x
    inc di
    loop .scan
    cmp byte [es:di], 0
    jne .x
    mov word [es:di], 2Eh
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
    mov ax, [16h]
    mov cx, 8
.shell:
    test ax, ax
    jz .psp
    mov es, ax
    cmp dword [es:6], 0C0h
    jne .next
    mov dword [es:6], 0F01DFEF0h
.next:
    mov bx, [es:16h]
    cmp bx, ax
    je .psp
    mov ax, bx
    loop .shell
.psp:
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
    mov ax, 352Fh
    int 21h
    mov [old2f], bx
    mov [old2f + 2], es
    mov dx, int2f
    mov ax, 252Fh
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
