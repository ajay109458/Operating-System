; boot/stage1/disk.asm
; BIOS INT 13h disk read utilities.
; Included into boot.asm — not assembled standalone.
;
; Disk geometry assumptions: LBA mode via INT 13h Extended (AH=42h).
; Falls back to CHS if extended BIOS is unavailable.

; check_lba_support: verify INT 13h extensions are available
; Input: DL = drive number
; Output: CF=0 if supported, CF=1 if not
; Clobbers: AX, BX, CX
check_lba_support:
    mov ah, 0x41
    mov bx, 0x55AA
    int 0x13
    jc .no_lba
    cmp bx, 0xAA55
    jne .no_lba
    clc
    ret
.no_lba:
    stc
    ret

; disk_read_lba: read sectors from disk using LBA addressing (INT 13h ext)
; Input:
;   DL    = drive number (0x80 for first hard disk)
;   EAX   = starting LBA
;   CX    = number of sectors to read
;   ES:BX = destination buffer
; Output: CF=0 on success, CF=1 on failure
; Clobbers: AX, SI, (stack-allocated DAP)
disk_read_lba:
    pusha

    ; Build Disk Address Packet (DAP) on the stack
    push dword 0            ; upper 32 bits of LBA = 0 (first 2TB)
    push eax                ; lower 32 bits of LBA
    push es                 ; destination segment
    push bx                 ; destination offset
    push cx                 ; sector count
    push word 0x10          ; DAP size = 16 bytes; reserved = 0

    mov si, sp              ; SI → DAP
    mov ah, 0x42            ; INT 13h extended read
    int 0x13

    add sp, 16              ; clean DAP off stack

    popa
    ret

; disk_read_retry: read with up to 3 retries on error
; Same interface as disk_read_lba
disk_read_retry:
    push cx
    mov cx, 3              ; retry count
.try:
    call disk_read_lba
    jnc .ok
    dec cx
    jz  .fail
    ; Reset drive before retry
    push ax
    mov ah, 0
    int 0x13
    pop ax
    jmp .try
.ok:
    pop cx
    clc
    ret
.fail:
    pop cx
    stc
    ret
