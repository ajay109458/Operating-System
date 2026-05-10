; boot/stage2/gdt.asm
; Global Descriptor Table for switching to Protected Mode and Long Mode.
; Included into stage2.asm.
;
; GDT layout:
;   0x00 — null descriptor (required by CPU)
;   0x08 — kernel code segment, 64-bit (DPL=0, execute/read)
;   0x10 — kernel data segment, 64-bit (DPL=0, read/write)
;   0x18 — kernel code segment, 32-bit (used during PM transition only)
;   0x20 — kernel data segment, 32-bit (used during PM transition only)

GDT_KERNEL_CODE_64 equ 0x08
GDT_KERNEL_DATA_64 equ 0x10
GDT_KERNEL_CODE_32 equ 0x18
GDT_KERNEL_DATA_32 equ 0x20

; install_gdt: load the GDT register (LGDT)
install_gdt:
    lgdt [gdt_descriptor]
    ret

; ── GDT entries ───────────────────────────────────────────────────────────────
;
; 64-bit descriptor format (8 bytes):
;   Bits 15:0   — limit[15:0]
;   Bits 39:16  — base[23:0]
;   Bits 47:40  — access byte (type, DPL, present)
;   Bits 51:48  — limit[19:16]
;   Bits 55:52  — flags (granularity, size, long, AVL)
;   Bits 63:56  — base[31:24]
;
; In 64-bit mode, base and limit are ignored for code/data descriptors.
; Only the access byte and flags matter.

align 8
gdt_start:

; Entry 0: Null descriptor
gdt_null:
    dq 0

; Entry 1 (0x08): 64-bit kernel code
;   Access: present=1, DPL=0, type=0b1000 (execute only) → 0x9A
;   Flags:  L=1 (64-bit), D=0 (must be 0 in 64-bit), G=1 → 0xA
gdt_code_64:
    dw 0xFFFF           ; limit[15:0]
    dw 0x0000           ; base[15:0]
    db 0x00             ; base[23:16]
    db 0x9A             ; access: present, DPL=0, code, execute/read
    db 0xAF             ; flags: G=1, L=1, D=0 + limit[19:16]=0xF
    db 0x00             ; base[31:24]

; Entry 2 (0x10): 64-bit kernel data
;   Access: present=1, DPL=0, type=0b0010 (read/write) → 0x92
gdt_data_64:
    dw 0xFFFF
    dw 0x0000
    db 0x00
    db 0x92             ; access: present, DPL=0, data, read/write
    db 0xCF             ; flags: G=1, B=1 (32-bit default) + limit[19:16]=0xF
    db 0x00

; Entry 3 (0x18): 32-bit kernel code (for PM transition)
gdt_code_32:
    dw 0xFFFF
    dw 0x0000
    db 0x00
    db 0x9A             ; access: present, DPL=0, code, execute/read
    db 0xCF             ; flags: G=1, D=1 (32-bit)
    db 0x00

; Entry 4 (0x20): 32-bit kernel data (for PM transition)
gdt_data_32:
    dw 0xFFFF
    dw 0x0000
    db 0x00
    db 0x92
    db 0xCF
    db 0x00

gdt_end:

gdt_descriptor:
    dw gdt_end - gdt_start - 1   ; GDT size - 1
    dd gdt_start                  ; linear base address of GDT (32-bit for now)
