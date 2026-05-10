; kernel/arch/x86_64/idt_stubs.asm
; 256 interrupt entry stubs and the common interrupt dispatcher.
;
; Each stub:
;   1. Pushes a dummy error code (for vectors that don't push one)
;   2. Pushes the vector number
;   3. Jumps to the common handler
;
; The common handler saves all registers, calls the C dispatcher,
; then restores registers and executes IRET.

[BITS 64]

; ── External C dispatcher ─────────────────────────────────────────────────────

extern interrupt_dispatch

; ── Macro: stub with NO CPU-pushed error code ─────────────────────────────────
; Pushes a zero error code to keep the frame uniform.
%macro ISR_NOERR 1
global isr_stub_%1
isr_stub_%1:
    push qword 0        ; dummy error code
    push qword %1       ; vector number
    jmp isr_common
%endmacro

; ── Macro: stub where CPU DOES push an error code ────────────────────────────
%macro ISR_ERR 1
global isr_stub_%1
isr_stub_%1:
    push qword %1       ; vector number (error code already on stack from CPU)
    jmp isr_common
%endmacro

; ── Exception stubs (vectors 0–31) ───────────────────────────────────────────

ISR_NOERR  0    ; #DE divide error
ISR_NOERR  1    ; #DB debug
ISR_NOERR  2    ; NMI
ISR_NOERR  3    ; #BP breakpoint
ISR_NOERR  4    ; #OF overflow
ISR_NOERR  5    ; #BR bound range exceeded
ISR_NOERR  6    ; #UD undefined opcode
ISR_NOERR  7    ; #NM no math coprocessor
ISR_ERR    8    ; #DF double fault (error code = 0, always)
ISR_NOERR  9    ; coprocessor segment overrun (reserved)
ISR_ERR   10    ; #TS invalid TSS
ISR_ERR   11    ; #NP segment not present
ISR_ERR   12    ; #SS stack segment fault
ISR_ERR   13    ; #GP general protection
ISR_ERR   14    ; #PF page fault
ISR_NOERR 15    ; reserved
ISR_NOERR 16    ; #MF x87 math fault
ISR_ERR   17    ; #AC alignment check
ISR_NOERR 18    ; #MC machine check
ISR_NOERR 19    ; #XM SIMD floating-point
ISR_NOERR 20    ; #VE virtualization
ISR_NOERR 21
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_NOERR 29
ISR_ERR   30    ; #SX security exception
ISR_NOERR 31

; ── IRQ stubs (vectors 32–47, after PIC remapping) ───────────────────────────

%assign i 32
%rep    48
    ISR_NOERR i
    %assign i i+1
%endrep

; ── Software interrupt + remaining vectors (48–255) ───────────────────────────

%assign i 80
%rep    176
    ISR_NOERR i
    %assign i i+1
%endrep

; ── Common interrupt handler ──────────────────────────────────────────────────
;
; Stack at entry (from bottom, growing up):
;   SS, RSP, RFLAGS, CS, RIP  ← pushed by CPU
;   error_code                ← pushed by CPU or stub (as 0)
;   vector                    ← pushed by stub
;   rax..r15                  ← we push these now
;
; Matches interrupt_frame_t in idt.h (fields in reverse push order).

isr_common:
    ; Save general-purpose registers
    push rax
    push rbx
    push rcx
    push rdx
    push rsi
    push rdi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15

    ; RSP now points to interrupt_frame_t
    mov rdi, rsp                ; arg1: pointer to frame
    call interrupt_dispatch

    ; Restore registers (reverse order of pushes)
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rdi
    pop rsi
    pop rdx
    pop rcx
    pop rbx
    pop rax

    ; Clean vector + error_code pushed by stubs
    add rsp, 16

    iretq                       ; restore RIP, CS, RFLAGS, RSP, SS

; ── Stub address table (exported for idt_init) ───────────────────────────────

section .rodata
global isr_stub_table
isr_stub_table:
%assign i 0
%rep 256
    dq isr_stub_%+ i
    %assign i i+1
%endrep
