; boot/stage1/boot.asm
; NovOS Stage 1 Bootloader — 512-byte MBR
;
; Execution flow:
;   BIOS loads this sector to 0x7C00 and jumps here.
;   We set up segments, print a banner, detect LBA support,
;   load Stage 2 from disk sectors 1-15, then jump to Stage 2.
;
; Assembled as a flat binary: nasm -f bin -o boot.bin boot.asm

[BITS 16]
[ORG 0x7C00]

STAGE2_LOAD_SEGMENT equ 0x0000     ; load stage2 to 0x0000:0x7E00
STAGE2_LOAD_OFFSET  equ 0x7E00     ; (immediately after boot sector)
STAGE2_LBA_START    equ 1          ; stage2 occupies sectors 1–15
STAGE2_SECTOR_COUNT equ 15         ; 15 * 512 = 7680 bytes for stage2

; ── Entry point ───────────────────────────────────────────────────────────────

_start:
    cli                             ; disable interrupts during setup

    ; Normalize CS:IP — some BIOSes jump to 0x07C0:0x0000 instead of 0x0000:0x7C00
    jmp 0x0000:.fix_cs
.fix_cs:

    ; Set up all data segments to 0
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov sp, 0x7C00                  ; stack grows down from where we loaded

    sti                             ; re-enable interrupts

    ; Save drive number provided by BIOS in DL
    mov [boot_drive], dl

    ; Print boot banner
    mov si, msg_banner
    call print_string
    call print_newline

    ; Check LBA support
    mov dl, [boot_drive]
    call check_lba_support
    jc .no_lba

    ; Load Stage 2
    mov si, msg_loading
    call print_string

    mov eax, STAGE2_LBA_START
    mov cx,  STAGE2_SECTOR_COUNT
    mov bx,  STAGE2_LOAD_OFFSET
    mov dl,  [boot_drive]
    call disk_read_retry
    jc  .disk_error

    ; Print success and jump
    mov si, msg_ok
    call print_string
    call print_newline

    ; Transfer control to Stage 2
    ; Pass boot drive in DL (Stage 2 expects it)
    mov dl, [boot_drive]
    jmp STAGE2_LOAD_SEGMENT:STAGE2_LOAD_OFFSET

.no_lba:
    mov si, msg_no_lba
    call print_string
    jmp .halt

.disk_error:
    mov si, msg_disk_err
    call print_string
    ; Print error code (AH = BIOS error code after INT 13h failure)
    mov ax, bx                      ; AH from disk_read_lba lives in BX after pusha/popa
    call print_hex_word
    call print_newline

.halt:
    cli
    hlt
    jmp .halt                       ; triple-fault guard

; ── Included utilities ────────────────────────────────────────────────────────

%include "print.asm"
%include "disk.asm"

; ── Data ──────────────────────────────────────────────────────────────────────

msg_banner:   db "NovOS Bootloader v0.1", 0
msg_loading:  db "Loading stage 2...", 0
msg_ok:       db " OK", 0
msg_no_lba:   db "ERROR: BIOS LBA extensions not supported.", 0x0D, 0x0A, 0
msg_disk_err: db "ERROR: Disk read failed. Code: ", 0

boot_drive:   db 0

; ── Padding and boot signature ────────────────────────────────────────────────
;
; The MBR is exactly 512 bytes.
; Bytes 446–509 are the partition table (left zero here — no partitions).
; Bytes 510–511 must be the 0x55AA boot signature.

times 446 - ($ - $$) db 0          ; pad code section to 446 bytes

; Partition table (4 entries × 16 bytes = 64 bytes) — all zeros
times 64 db 0

; Boot signature
dw 0xAA55
