; boot/stage2/paging.asm
; Set up identity-mapped page tables for the first 4GB using 2MB huge pages.
; This is the minimal paging needed to enter Long Mode.
;
; Layout at PML4_BASE (0x1000):
;   0x1000 — PML4 table (1 entry → PDPT at 0x2000)
;   0x2000 — PDPT table (4 entries → PDs at 0x3000–0x6000)
;   0x3000 — PD for GiB 0 (512 × 2MB entries covering 0x00000000–0x3FFFFFFF)
;   0x4000 — PD for GiB 1 (0x40000000–0x7FFFFFFF)
;   0x5000 — PD for GiB 2 (0x80000000–0xBFFFFFFF)
;   0x6000 — PD for GiB 3 (0xC0000000–0xFFFFFFFF)
;
; All pages: present=1, writable=1, huge(2MB)=1 → flags = 0b10000011 = 0x83

PML4_BASE   equ 0x1000
PDPT_BASE   equ 0x2000
PD0_BASE    equ 0x3000
PD1_BASE    equ 0x4000
PD2_BASE    equ 0x5000
PD3_BASE    equ 0x6000

PAGE_PRESENT  equ (1 << 0)
PAGE_WRITABLE equ (1 << 1)
PAGE_HUGE     equ (1 << 7)
PAGE_FLAGS    equ PAGE_PRESENT | PAGE_WRITABLE | PAGE_HUGE

; setup_paging: zero tables, populate entries, load CR3
; Called from 32-bit protected mode before enabling Long Mode.
; Clobbers: EAX, ECX, EDI
setup_paging:
    ; Zero all page table memory (0x1000–0x6FFF = 24KB)
    mov edi, PML4_BASE
    mov ecx, (0x7000 - PML4_BASE) / 4
    xor eax, eax
    rep stosd

    ; PML4[0] → PDPT (present + writable, no huge bit on PML4 entries)
    mov dword [PML4_BASE], PDPT_BASE | PAGE_PRESENT | PAGE_WRITABLE

    ; PDPT[0..3] → four page directories (one per GiB)
    mov dword [PDPT_BASE +  0], PD0_BASE | PAGE_PRESENT | PAGE_WRITABLE
    mov dword [PDPT_BASE +  8], PD1_BASE | PAGE_PRESENT | PAGE_WRITABLE
    mov dword [PDPT_BASE + 16], PD2_BASE | PAGE_PRESENT | PAGE_WRITABLE
    mov dword [PDPT_BASE + 24], PD3_BASE | PAGE_PRESENT | PAGE_WRITABLE

    ; Fill each PD: 512 entries of 2MB huge pages
    ; PD0: maps physical 0x000_00000 – 0x3FF_E0000
    mov edi, PD0_BASE
    mov eax, PAGE_FLAGS             ; physical 0x000_00000, flags
    mov ecx, 512
.fill_pd0:
    mov dword [edi], eax
    mov dword [edi + 4], 0          ; upper 32 bits of physical address
    add edi, 8
    add eax, 0x200000               ; each entry covers 2MB
    dec ecx
    jnz .fill_pd0

    ; PD1: maps physical 0x40000000 – 0x7FFFFFFF
    mov edi, PD1_BASE
    mov eax, 0x40000000 | PAGE_FLAGS
    mov ecx, 512
.fill_pd1:
    mov dword [edi], eax
    mov dword [edi + 4], 0
    add edi, 8
    add eax, 0x200000
    dec ecx
    jnz .fill_pd1

    ; PD2: maps physical 0x80000000 – 0xBFFFFFFF
    mov edi, PD2_BASE
    mov eax, 0x80000000 | PAGE_FLAGS
    mov ecx, 512
.fill_pd2:
    mov dword [edi], eax
    mov dword [edi + 4], 0
    add edi, 8
    add eax, 0x200000
    dec ecx
    jnz .fill_pd2

    ; PD3: maps physical 0xC0000000 – 0xFFFFFFFF
    mov edi, PD3_BASE
    mov eax, 0xC0000000 | PAGE_FLAGS
    mov ecx, 512
.fill_pd3:
    mov dword [edi], eax
    mov dword [edi + 4], 0
    add edi, 8
    add eax, 0x200000
    dec ecx
    jnz .fill_pd3

    ; Load CR3 with PML4 base address
    mov eax, PML4_BASE
    mov cr3, eax
    ret
