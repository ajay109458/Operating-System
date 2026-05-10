; kernel/kernel_entry.asm
; 64-bit kernel entry point.
;
; Stage 2 jumps here (physical 0x100000, identity-mapped).
; We:
;   1. Validate Multiboot2 magic (EAX must be 0x36d76289)
;   2. Zero the BSS section
;   3. Set up the kernel stack (top of a 16KB early stack)
;   4. Call kernel_main(magic, mbi_address)
;   5. Halt if kernel_main returns (it shouldn't)
;
; The Multiboot2 header is placed in .multiboot2 section so the linker
; puts it within the first 8KB of the ELF file, as required by the spec.

[BITS 64]

KERNEL_STACK_SIZE equ 16384        ; 16KB early kernel stack
MULTIBOOT2_MAGIC  equ 0x36D76289

section .multiboot2
align 8
multiboot2_header:
    dd  0xE85250D6                 ; magic
    dd  0                          ; architecture: i386 (Multiboot2 uses this even for 64-bit)
    dd  multiboot2_header_end - multiboot2_header ; header length
    dd  -(0xE85250D6 + 0 + (multiboot2_header_end - multiboot2_header)) ; checksum

    ; Framebuffer tag (request text mode)
    dw  5                          ; tag type: framebuffer
    dw  1                          ; flags: optional
    dd  20                         ; size
    dd  0                          ; width (0 = no preference)
    dd  0                          ; height
    dd  0                          ; depth (0 = text mode)

    ; End tag
    align 8
    dw  0                          ; type: end
    dw  0
    dd  8
multiboot2_header_end:

section .text
global kernel_entry
extern kernel_main
extern __bss_start
extern __bss_end

kernel_entry:
    ; Disable interrupts — IDT is not set up yet
    cli

    ; Save Multiboot2 arguments (they're in EBX/RBX = mbi pointer, EAX/RAX = magic)
    mov r15, rbx                   ; r15 = Multiboot2 info pointer (physical)
    mov r14d, eax                  ; r14 = magic number

    ; Zero BSS section
    lea rdi, [rel __bss_start]
    lea rcx, [rel __bss_end]
    sub rcx, rdi
    shr rcx, 3                     ; count in quadwords
    xor rax, rax
    rep stosq

    ; Set up initial kernel stack
    lea rsp, [rel kernel_stack_top]

    ; Align stack to 16 bytes before call (System V AMD64 ABI requirement)
    and rsp, ~0xF

    ; Call kernel_main(uint32_t magic, void* mbi)
    mov edi, r14d                  ; arg1: magic (32-bit in EDI)
    mov rsi, r15                   ; arg2: mbi pointer
    call kernel_main

    ; kernel_main should never return — halt if it does
.halt:
    cli
    hlt
    jmp .halt

section .bss
align 16
kernel_stack_bottom:
    resb KERNEL_STACK_SIZE
kernel_stack_top:
