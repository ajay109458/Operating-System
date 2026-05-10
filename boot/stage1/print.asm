; boot/stage1/print.asm
; BIOS INT 10h print utilities for real mode.
; Included into boot.asm — not assembled standalone.

; print_string: print a NUL-terminated string via BIOS INT 10h / AH=0Eh
; Input: SI = pointer to string
; Clobbers: AX, BX, SI
print_string:
    pusha
    mov bh, 0              ; page 0
    mov bl, 0x0F           ; bright white on black
.loop:
    lodsb                  ; AL = *SI++
    test al, al
    jz .done
    mov ah, 0x0E           ; BIOS: teletype output
    int 0x10
    jmp .loop
.done:
    popa
    ret

; print_hex_word: print 16-bit value in AX as 4 hex digits
; Input: AX = value to print
; Clobbers: AX, BX, CX, DX
print_hex_word:
    pusha
    mov cx, 4              ; 4 hex digits
    mov bx, ax
.digit:
    rol bx, 4              ; rotate next nibble into low 4 bits
    mov al, bl
    and al, 0x0F
    add al, '0'
    cmp al, '9'
    jle .print_digit
    add al, 7              ; 'A'-'9'-1 adjustment for A-F
.print_digit:
    mov ah, 0x0E
    mov bh, 0
    int 0x10
    dec cx
    jnz .digit
    popa
    ret

; print_newline: print CR+LF
print_newline:
    pusha
    mov ah, 0x0E
    mov bh, 0
    mov al, 0x0D           ; carriage return
    int 0x10
    mov al, 0x0A           ; line feed
    int 0x10
    popa
    ret
