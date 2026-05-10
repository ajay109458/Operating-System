; boot/stage2/stage2.asm
; NovOS Stage 2 Loader
;
; Loaded by Stage 1 to 0x0000:0x7E00.
; Responsibilities:
;   1. Print status in Real Mode
;   2. Enable A20 line
;   3. Detect memory (BIOS E820)
;   4. Load GDT and enter Protected Mode
;   5. Set up identity-mapped page tables
;   6. Check for Long Mode support
;   7. Enter 64-bit Long Mode
;   8. Jump to kernel_entry (loaded at physical 0x00100000)
;
; Assembled as flat binary: nasm -f bin -o stage2.bin stage2.asm

[BITS 16]
[ORG 0x7E00]

KERNEL_LOAD_ADDR  equ 0x00100000   ; 1MB — kernel ELF loaded here
KERNEL_ENTRY_VIRT equ 0x00100000   ; entry point (identity-mapped during boot)

; ── Real Mode setup ───────────────────────────────────────────────────────────

stage2_start:
    ; Ensure segments are clean (Stage 1 set them, but be safe)
    xor ax, ax
    mov ds, ax
    mov es, ax

    mov si, msg_stage2
    call rm_print
    call rm_newline

    ; ── Enable A20 ────────────────────────────────────────────────────────────
    mov si, msg_a20
    call rm_print

    call enable_a20
    jc .a20_fail

    mov si, msg_ok
    call rm_print
    call rm_newline
    jmp .a20_done
.a20_fail:
    mov si, msg_fail
    call rm_print
    call rm_newline
.a20_done:

    ; ── Detect memory (E820) ──────────────────────────────────────────────────
    mov si, msg_memory
    call rm_print
    call detect_memory          ; stores map at E820_MAP_ADDR, count in E820_COUNT
    mov si, msg_ok
    call rm_print
    call rm_newline

    ; ── Load GDT ──────────────────────────────────────────────────────────────
    call install_gdt

    ; ── Enter Protected Mode ──────────────────────────────────────────────────
    cli
    mov eax, cr0
    or eax, 1                   ; CR0.PE = 1
    mov cr0, eax

    ; Far jump to flush pipeline and load CS with 32-bit code descriptor
    jmp GDT_KERNEL_CODE_32:.pm_entry

; ── 32-bit Protected Mode ─────────────────────────────────────────────────────

[BITS 32]
.pm_entry:
    ; Set up 32-bit data segments
    mov ax, GDT_KERNEL_DATA_32
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x7C00             ; use same stack (below Stage 1)

    ; ── Check CPUID and Long Mode ─────────────────────────────────────────────
    call check_cpuid
    jc .no_cpuid
    call check_long_mode
    jc .no_long_mode

    ; ── Set up page tables ────────────────────────────────────────────────────
    call setup_paging

    ; ── Enter Long Mode ───────────────────────────────────────────────────────
    call enter_long_mode        ; does not return here — jumps to long_mode_entry

.no_cpuid:
.no_long_mode:
    ; Write error to VGA directly (string at offset in memory)
    mov esi, pm_msg_no_lm
    mov edi, 0xB8000
.error_print:
    lodsb
    test al, al
    jz .halt32
    mov ah, 0x4F               ; white on red
    stosw
    jmp .error_print
.halt32:
    cli
    hlt
    jmp .halt32

; ── 64-bit Long Mode entry ────────────────────────────────────────────────────

[BITS 64]
long_mode_entry:
    ; Set up 64-bit data segments (null selector is fine for data in LM)
    mov ax, GDT_KERNEL_DATA_64
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    ; Set up a 64-bit stack below the kernel load address
    mov rsp, 0x00090000         ; 576KB — safe region below 1MB for early stack

    ; Jump to the kernel (loaded at 1MB by Stage 1)
    ; kernel_entry.asm sets up the final higher-half stack and calls kernel_main()
    mov rax, KERNEL_ENTRY_VIRT
    jmp rax

; ── Included modules ─────────────────────────────────────────────────────────

%include "a20.asm"
%include "gdt.asm"
%include "paging.asm"
%include "long_mode.asm"
%include "detect_memory.asm"

; ── Real mode print helpers ───────────────────────────────────────────────────

[BITS 16]
rm_print:
    pusha
    mov bh, 0
    mov bl, 0x07
.loop:
    lodsb
    test al, al
    jz .done
    mov ah, 0x0E
    int 0x10
    jmp .loop
.done:
    popa
    ret

rm_newline:
    pusha
    mov ah, 0x0E
    mov bh, 0
    mov al, 0x0D
    int 0x10
    mov al, 0x0A
    int 0x10
    popa
    ret

; ── Data ─────────────────────────────────────────────────────────────────────

[BITS 16]
msg_stage2:  db "Stage 2 loader active.", 0
msg_a20:     db "Enabling A20... ", 0
msg_memory:  db "Detecting memory... ", 0
msg_ok:      db "[OK]", 0
msg_fail:    db "[WARN: A20 may be disabled]", 0

[BITS 32]
pm_msg_no_lm: db "ERROR: 64-bit Long Mode not supported by this CPU.", 0
