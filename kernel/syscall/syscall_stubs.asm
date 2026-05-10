; syscall_stubs.asm — SYSCALL/SYSRET kernel entry point
;
; x86_64 SYSCALL instruction mechanics:
;   • Saves RIP → RCX,  RFLAGS → R11
;   • Loads RIP from IA32_LSTAR MSR (points to syscall_entry below)
;   • Loads CS/SS from IA32_STAR MSR (kernel code/data segments)
;   • Clears RFLAGS bits in IA32_FMASK MSR (we clear IF to disable IRQs)
;   • Does NOT change RSP — we must switch stacks manually
;
; SYSRET instruction mechanics:
;   • Restores RIP ← RCX,  RFLAGS ← R11 (with IF forced on for compat mode)
;   • Loads user CS/SS from IA32_STAR MSR upper bits
;   • Does NOT restore RSP — we must do that before SYSRET
;
; Stack switch:
;   We store the per-CPU kernel RSP in IA32_KERNEL_GS_BASE and use SWAPGS
;   to swap GS base with that value, giving us a scratch register.
;   For simplicity in NovOS (single CPU, no per-CPU data yet), we use a
;   fixed kernel syscall stack defined in BSS below.
;
; Register usage across the entry/exit sequence:
;   RCX  = user RIP  (must be preserved for SYSRET)
;   R11  = user RFLAGS (must be preserved for SYSRET)
;   All other registers may be clobbered by the C handler; we save/restore
;   the callee-saves (RBX, RBP, R12-R15) per the System V ABI.

bits 64

extern syscall_dispatch      ; C dispatcher defined in syscall_table.c
extern g_current_proc        ; process_t * (used to fetch kernel stack)
extern proc_signal_deliver   ; called on every return to user space

section .bss
align 16
syscall_kstack_bot:
    resb 32768               ; 32 KB kernel syscall stack
syscall_kstack_top:          ; RSP is set here on syscall entry

section .data
; Saved user RSP — single-CPU: one global slot is sufficient
g_user_rsp: dq 0

section .text
global syscall_entry
global syscall_init_asm

; ── syscall_entry ────────────────────────────────────────────────────────────
;
; Called directly by SYSCALL; interrupts are already disabled (RFLAGS.IF = 0
; because FMASK clears bit 9).
;
; On entry (from SYSCALL):
;   RAX = syscall number
;   RDI = arg1, RSI = arg2, RDX = arg3, R10 = arg4, R8 = arg5, R9 = arg6
;   RCX = saved user RIP
;   R11 = saved user RFLAGS
;   RSP = user stack (NOT yet switched)

syscall_entry:
    ; Switch to kernel stack before touching any stack memory.
    mov [rel g_user_rsp], rsp
    mov rsp, syscall_kstack_top

    ; Build syscall_frame_t on the kernel stack.
    ; Push in REVERSE field order (struct is laid out top-to-bottom).
    push qword [rel g_user_rsp]  ; rsp  (user RSP)
    push rdi                     ; rdi  (arg1)
    push rsi                     ; rsi  (arg2)
    push rdx                     ; rdx  (arg3)
    push rcx                     ; rcx  (return RIP — must survive to SYSRET)
    push rax                     ; rax  (syscall number / return value)
    push r8                      ; r8   (arg6)
    push r9                      ; r9   (arg5)
    push r10                     ; r10  (arg4)
    push r11                     ; r11  (saved RFLAGS)
    push rbx                     ; callee-saved
    push rbp                     ; callee-saved
    push r12                     ; callee-saved
    push r13                     ; callee-saved
    push r14                     ; callee-saved
    push r15                     ; callee-saved

    ; Enable interrupts now that we are on the kernel stack.
    sti

    ; Call the C dispatcher with a pointer to the frame.
    mov rdi, rsp
    call syscall_dispatch        ; return value in RAX

    ; Disable interrupts before restoring user context.
    cli

    ; Deliver any pending signals before returning to user space.
    call proc_signal_deliver

    ; Restore callee-saved registers.
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx

    ; Restore arg/syscall registers from frame.
    pop r11                      ; RFLAGS for SYSRET
    pop r10
    pop r9
    pop r8
    add rsp, 8                   ; skip rax slot (return value already in RAX)
    pop rcx                      ; return RIP for SYSRET
    add rsp, 8                   ; skip rdx (arg3, already handled)
    add rsp, 8                   ; skip rsi (arg2)
    add rsp, 8                   ; skip rdi (arg1)

    ; Restore user RSP.
    mov rsp, [rel g_user_rsp]

    ; Return to user space.  SYSRET restores RIP←RCX and RFLAGS←R11.
    ; It also sets CS to user code segment from IA32_STAR[63:48]+16
    ; and SS to user data segment from IA32_STAR[63:48]+8.
    o64 sysret

; ── syscall_init_asm — write SYSCALL MSRs ────────────────────────────────────
;
; Called from syscall_init() in validation.c after the C environment is ready.
;
;   IA32_STAR    (0xC0000081): segment selectors for SYSCALL/SYSRET
;     [47:32] kernel CS (must be 0x08: kernel code segment in our GDT)
;     [63:48] user CS-8 (for 64-bit SYSRET user CS = [63:48]+16, SS = [63:48]+8)
;     We use 0x18 here so user CS = 0x20+16=impossible — revisit with real user GDT.
;     Typical Linux layout: STAR = 0x0023_0010_0000_0000
;       kernel CS = 0x10 (ring 0 code, 64-bit)
;       user   CS = 0x23+16=impossible … let's use the standard Linux values:
;       [63:48] = 0x0023  → user SS = 0x23, user CS = 0x2B (0x23+8)
;       [47:32] = 0x0010  → kernel CS = 0x10, kernel SS = 0x18
;
;   IA32_LSTAR   (0xC0000082): SYSCALL target RIP = &syscall_entry
;   IA32_FMASK   (0xC0000084): bits to clear in RFLAGS on SYSCALL
;                               bit 9 = IF (disable interrupts)
;                               bit 8 = TF (clear trap flag)
;
; Parameters: none (uses fixed constants matching our GDT).

syscall_init_asm:
    ; Write IA32_STAR
    mov ecx, 0xC0000081
    mov edx, 0x00230010     ; [63:32]: bits 63:48 = 0x0023, bits 47:32 = 0x0010
    xor eax, eax            ; [31:0] = 0
    wrmsr

    ; Write IA32_LSTAR = &syscall_entry
    mov ecx, 0xC0000082
    mov rax, syscall_entry
    mov rdx, rax
    shr rdx, 32
    wrmsr

    ; Write IA32_FMASK: clear IF (bit 9) and TF (bit 8) on SYSCALL
    mov ecx, 0xC0000084
    mov eax, 0x00000300     ; bits 9 and 8
    xor edx, edx
    wrmsr

    ; Enable SYSCALL/SYSRET by setting SCE bit (bit 0) in IA32_EFER (0xC0000080)
    mov ecx, 0xC0000080     ; IA32_EFER
    rdmsr
    or  eax, 1              ; SCE = bit 0
    wrmsr

    ret
