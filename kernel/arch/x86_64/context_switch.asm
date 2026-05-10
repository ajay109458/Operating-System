; kernel/arch/x86_64/context_switch.asm
; Low-level context switch: save callee-saved registers, swap stacks, restore.
;
; Prototype (matches cpu_context_t layout in scheduler.h):
;   void switch_context(cpu_context_t *from, cpu_context_t *to);
;
; The System V AMD64 ABI requires the callee to preserve:
;   RBP, RBX, R12, R13, R14, R15
; RAX, RCX, RDX, RSI, RDI, R8–R11 are caller-saved (already on stack if needed).
;
; cpu_context_t layout (offsets):
;   0:  rbp
;   8:  rbx
;   16: r12
;   24: r13
;   32: r14
;   40: r15
;   48: rip
;   56: rsp

[BITS 64]

global switch_context

switch_context:
    ; RDI = from (cpu_context_t*)
    ; RSI = to   (cpu_context_t*)

    ; ── Save 'from' context ───────────────────────────────────────────────────
    mov [rdi +  0], rbp
    mov [rdi +  8], rbx
    mov [rdi + 16], r12
    mov [rdi + 24], r13
    mov [rdi + 32], r14
    mov [rdi + 40], r15

    ; Save RSP
    mov [rdi + 56], rsp

    ; Save RIP: the 'from' thread will resume at .resume_here
    lea rax, [rel .resume_here]
    mov [rdi + 48], rax

    ; ── Restore 'to' context ──────────────────────────────────────────────────
    mov rbp, [rsi +  0]
    mov rbx, [rsi +  8]
    mov r12, [rsi + 16]
    mov r13, [rsi + 24]
    mov r14, [rsi + 32]
    mov r15, [rsi + 40]

    ; Restore RSP first — we switch stacks here
    mov rsp, [rsi + 56]

    ; Jump to saved RIP (either .resume_here or the thread's entry function)
    jmp [rsi + 48]

.resume_here:
    ret     ; return to whoever called switch_context in the 'from' thread
