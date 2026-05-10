; boot/stage2/a20.asm
; A20 line enable routines.
; The A20 line must be enabled before accessing memory above 1MB.
; We try three methods in order: BIOS → Fast A20 → Keyboard controller.
; Included into stage2.asm.

; enable_a20: try all methods, verify, then return
; Returns: CF=0 success, CF=1 failure (very rare)
enable_a20:
    ; First check if A20 is already enabled
    call a20_check
    jnc .done                   ; already enabled

    ; Method 1: BIOS INT 15h, AX=2401h
    call a20_bios
    call a20_check
    jnc .done

    ; Method 2: Fast A20 (port 0x92)
    call a20_fast
    call a20_check
    jnc .done

    ; Method 3: PS/2 keyboard controller
    call a20_kbd
    call a20_check
    jnc .done

    stc                         ; all methods failed
    ret
.done:
    clc
    ret

; a20_check: test if A20 is active
; Technique: write value to 0x0000:0x0500, then check 0xFFFF:0x0510.
; If they alias (A20 disabled), the wrapped address is the same.
; Output: CF=0 if enabled, CF=1 if disabled
a20_check:
    push es
    push di
    push fs
    push si

    xor ax, ax
    mov es, ax
    mov di, 0x0500

    mov ax, 0xFFFF
    mov fs, ax
    mov si, 0x0510

    mov al, [es:di]
    push ax                     ; save original value at 0x0500
    mov al, [fs:si]
    push ax                     ; save original value at 0xFFFF:0x0510

    mov byte [es:di], 0x00
    mov byte [fs:si], 0xFF

    cmp byte [es:di], 0xFF      ; if aliased, A20 is disabled
    pop ax
    mov [fs:si], al             ; restore
    pop ax
    mov [es:di], al             ; restore

    pop si
    pop fs
    pop di
    pop es

    je .disabled
    clc
    ret
.disabled:
    stc
    ret

; a20_bios: enable A20 via BIOS INT 15h AX=2401h
a20_bios:
    pusha
    mov ax, 0x2401
    int 0x15
    popa
    ret

; a20_fast: enable A20 via port 0x92 (Fast A20 Gate)
a20_fast:
    push ax
    in al, 0x92
    test al, 2
    jnz .done               ; already set
    or al, 2
    and al, 0xFE            ; don't trigger fast reset (bit 0)
    out 0x92, al
.done:
    pop ax
    ret

; a20_kbd: enable A20 via PS/2 keyboard controller (8042)
a20_kbd:
    pusha
    call .wait_input
    mov al, 0xAD            ; disable keyboard
    out 0x64, al

    call .wait_input
    mov al, 0xD0            ; read output port
    out 0x64, al

    call .wait_output
    in al, 0x60
    push ax

    call .wait_input
    mov al, 0xD1            ; write output port
    out 0x64, al

    call .wait_input
    pop ax
    or al, 2                ; set A20 bit
    out 0x60, al

    call .wait_input
    mov al, 0xAE            ; enable keyboard
    out 0x64, al

    call .wait_input
    popa
    ret

.wait_input:                ; wait until 8042 input buffer empty
    in al, 0x64
    test al, 2
    jnz .wait_input
    ret

.wait_output:               ; wait until 8042 output buffer full
    in al, 0x64
    test al, 1
    jz .wait_output
    ret
