; boot/stage2/detect_memory.asm
; BIOS E820 memory detection.
; Builds an array of memory map entries at E820_MAP_ADDR.
; Included into stage2.asm.

E820_MAP_ADDR equ 0x8000        ; store memory map at 0x8000
E820_COUNT    equ 0x7FF8        ; store entry count as uint32 at 0x7FF8
E820_MAGIC    equ 0x534D4150    ; "SMAP"

; detect_memory: call INT 15h E820 and build memory map
; Must be called in Real Mode.
; Clobbers: EAX, EBX, ECX, EDX, EDI
detect_memory:
    pusha

    mov dword [E820_COUNT], 0   ; initialize count to 0
    mov edi, E820_MAP_ADDR      ; destination for entries
    xor ebx, ebx                ; continuation = 0 (first call)

.loop:
    mov eax, 0xE820
    mov edx, E820_MAGIC
    mov ecx, 24                 ; request 24-byte entries (with ACPI 3.0 ext attrs)
    int 0x15

    jc .done                    ; CF=1: end of list or error
    cmp eax, E820_MAGIC
    jne .done                   ; bad magic → stop

    test cx, cx
    jz .next                    ; 0-length entry — skip
    cmp cx, 20
    jl .next                    ; too short — skip

    inc dword [E820_COUNT]
    add edi, 24                 ; advance to next entry slot

.next:
    test ebx, ebx
    jz .done                    ; EBX=0 after last entry
    jmp .loop

.done:
    popa
    ret
