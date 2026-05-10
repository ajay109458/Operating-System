; boot/stage2/long_mode.asm
; CPUID checks and the actual jump from Protected Mode to Long Mode.
; Included into stage2.asm.

EFER_MSR    equ 0xC0000080
EFER_LME    equ (1 << 8)          ; Long Mode Enable
EFER_NXE    equ (1 << 11)         ; No-Execute Enable

; check_cpuid: verify CPUID instruction is supported
; Tests if bit 21 (ID flag) of EFLAGS is writable.
; Output: CF=0 supported, CF=1 not supported
check_cpuid:
    pushfd
    pop eax
    mov ecx, eax
    xor eax, (1 << 21)            ; flip ID bit
    push eax
    popfd
    pushfd
    pop eax
    push ecx
    popfd                         ; restore original flags
    xor eax, ecx
    jz .no_cpuid
    clc
    ret
.no_cpuid:
    stc
    ret

; check_long_mode: verify the CPU supports 64-bit Long Mode
; Output: CF=0 supported, CF=1 not supported
check_long_mode:
    ; Check extended CPUID leaves are available
    mov eax, 0x80000000
    cpuid
    cmp eax, 0x80000001
    jb .no_lm

    ; Check Long Mode bit (CPUID.80000001H:EDX[29])
    mov eax, 0x80000001
    cpuid
    test edx, (1 << 29)
    jz .no_lm
    clc
    ret
.no_lm:
    stc
    ret

; enter_long_mode: transition from 32-bit PM to 64-bit LM
; Must be called in 32-bit protected mode with paging tables already set up.
; After this call, we execute in 64-bit mode and jump to long_mode_entry.
[BITS 32]
enter_long_mode:
    ; 1. Enable PAE in CR4 (Physical Address Extension — required for Long Mode)
    mov eax, cr4
    or eax, (1 << 5)              ; CR4.PAE = 1
    mov cr4, eax

    ; 2. Set LME bit in EFER MSR
    mov ecx, EFER_MSR
    rdmsr
    or eax, EFER_LME | EFER_NXE
    wrmsr

    ; 3. Enable paging + protected mode (CR0.PG = CR0.PE = 1)
    ; (PE is already set; just need to set PG)
    mov eax, cr0
    or eax, (1 << 31)             ; CR0.PG = 1
    mov cr0, eax

    ; 4. Far jump to 64-bit code segment — this activates Long Mode
    ;    GDT_KERNEL_CODE_64 = 0x08
    jmp 0x08:long_mode_entry
