# Phase 8 — System Calls

## Overview

Phase 8 connects user-space programs to the kernel through the `SYSCALL`/`SYSRET`
instruction pair.  After this phase:

- A user-mode ELF binary can call `write(1, "hello\n", 6)` and see output.
- `fork()`, `execve()`, `exit()`, `waitpid()`, `kill()` are available.
- `brk()` and `mmap(MAP_ANON)` let programs manage their own heap.
- Signal masks and handlers can be installed via `sigaction()` / `sigprocmask()`.

---

## 1. x86_64 Fast Syscall: SYSCALL / SYSRET

On x86_64, the preferred syscall mechanism is the `SYSCALL` instruction.
Unlike the older `int 0x80`, it does **not** push flags or switch stacks
automatically — the kernel must do both explicitly.

### Relevant MSRs

| MSR | Address | Purpose |
|---|---|---|
| `IA32_EFER` | `0xC0000080` | Set SCE bit (bit 0) to enable SYSCALL |
| `IA32_STAR` | `0xC0000081` | Segment selectors for kernel/user |
| `IA32_LSTAR` | `0xC0000082` | Target RIP for 64-bit SYSCALL (our entry) |
| `IA32_FMASK` | `0xC0000084` | RFLAGS bits to clear (we clear IF + TF) |

### IA32_STAR Layout

```
Bits [63:48]  → User CS base  (for SYSRET: CS = [63:48]+16, SS = [63:48]+8)
Bits [47:32]  → Kernel CS     (loaded on SYSCALL)
Bits [31:0]   → Reserved (0)
```

NovOS GDT layout:
```
0x08 — Kernel code (64-bit)
0x10 — Kernel data
0x18 — User code  (32-bit compat, unused)
0x20 — User data
0x28 — User code  (64-bit)
```

STAR = `0x0023_0010_0000_0000`:
- [63:48] = `0x0023` → SYSRET user SS = `0x23`, user CS = `0x2B`
- [47:32] = `0x0010` → SYSCALL kernel CS = `0x10`

### Calling Convention

```
IN:
  RAX = syscall number
  RDI = arg1, RSI = arg2, RDX = arg3, R10 = arg4, R8 = arg5, R9 = arg6
  RSP = user stack (NOT switched by hardware)
  RCX = destroyed (SYSCALL saves user RIP here)
  R11 = destroyed (SYSCALL saves user RFLAGS here)

OUT:
  RAX = return value (negative = -errno)
  RCX = user RIP  (for SYSRET)
  R11 = user RFLAGS (for SYSRET)
  All other registers: preserved (kernel saves them)
```

---

## 2. Kernel Entry Sequence (`syscall_stubs.asm`)

```nasm
syscall_entry:
    ; 1. Save user RSP; switch to kernel stack
    mov [g_user_rsp], rsp
    mov rsp, syscall_kstack_top

    ; 2. Build syscall_frame_t on kernel stack (all registers)
    push [g_user_rsp]   ; rsp
    push rdi            ; arg1
    push rsi            ; arg2
    push rdx            ; arg3
    push rcx            ; user RIP (needed by SYSRET)
    push rax            ; syscall number
    push r8, r9, r10, r11, rbx, rbp, r12-r15

    ; 3. Enable interrupts (now safe on kernel stack)
    sti

    ; 4. Dispatch to C
    mov rdi, rsp
    call syscall_dispatch    ; returns value in RAX

    ; 5. Disable interrupts before touching user context
    cli

    ; 6. Deliver pending signals (one per syscall return)
    call proc_signal_deliver

    ; 7. Restore registers; restore user RSP
    pop r15 ... pop rbx
    pop r11 (rflags)
    pop r10, r9, r8
    ; skip rax (return value already set)
    pop rcx             ; user RIP for SYSRET
    ; skip rdx, rsi, rdi
    mov rsp, [g_user_rsp]

    ; 8. Return to user space
    o64 sysret
```

The `o64` prefix forces the 64-bit form of `SYSRET`, which sets CS to the
64-bit user code segment rather than the 32-bit compatibility segment.

---

## 3. Syscall Dispatch Table (`syscall_table.c`)

```c
typedef int64_t (*syscall_fn_t)(syscall_frame_t *);

static const syscall_fn_t syscall_table[NSYSCALLS] = {
    [SYS_read]  = sys_read,
    [SYS_write] = sys_write,
    // ...
};

int64_t syscall_dispatch(syscall_frame_t *frame) {
    uint64_t nr = frame->rax;
    if (nr >= NSYSCALLS || !syscall_table[nr]) return -ENOSYS;
    int64_t ret = syscall_table[nr](frame);
    frame->rax = ret;   // entry stub reads return value from frame
    return ret;
}
```

---

## 4. User-Space Safety (`validation.c`)

Every pointer received from user space must be validated before the kernel
dereferences it.  The two main checks:

```c
bool access_ok(const void *uaddr, size_t len);
// True if [uaddr, uaddr+len) is entirely below USER_SPACE_END.

int copy_from_user(void *kdst, const void *usrc, size_t n);
int copy_to_user(void *udst, const void *ksrc, size_t n);
// Return -EFAULT if access_ok fails; otherwise memcpy.
```

A real OS also needs to handle **hardware page faults** that occur during
the copy (e.g., the user passed a valid-looking but unmapped address).  This
is typically done with a `fixup` table:  the page-fault handler checks if
the faulting RIP is inside a copy routine and, if so, jumps to a recovery
label that returns `-EFAULT` without killing the kernel.  This is a
Phase 9 extension in NovOS.

---

## 5. Implemented Syscalls

### I/O

| Number | Name | Description |
|---|---|---|
| 0 | `read` | Read from fd (pipe or stdin) |
| 1 | `write` | Write to fd (pipe, stdout/stderr via serial) |
| 2 | `open` | Stub — returns `-ENOSYS` until VFS (Phase 9) |
| 3 | `close` | Release an fd |
| 22 | `pipe` | Create anonymous pipe; returns `[rfd, wfd]` |
| 32 | `dup` | Duplicate an fd |
| 33 | `dup2` | Duplicate fd to a specific number |

### Memory

| Number | Name | Description |
|---|---|---|
| 9 | `mmap` | Anonymous private mappings (`MAP_ANON|MAP_PRIVATE`) |
| 11 | `munmap` | Stub (leaks pages; freed on process exit) |
| 12 | `brk` | Expand/shrink the heap break |

### Process

| Number | Name | Description |
|---|---|---|
| 39 | `getpid` | Return calling process's PID |
| 57 | `fork` | Clone process (CoW) |
| 59 | `execve` | Load ELF (VFS stub for now) |
| 60 | `exit` | Terminate, become zombie |
| 61 | `wait4` | Wait for child to exit |
| 62 | `kill` | Send signal to PID |
| 110 | `getppid` | Return parent's PID |

### Signals

| Number | Name | Description |
|---|---|---|
| 13 | `rt_sigaction` | Install signal handler |
| 14 | `rt_sigprocmask` | Block/unblock signals |
| 15 | `rt_sigreturn` | Return from signal handler (trampoline) |

---

## 6. Exercises

### Beginner

**8-B1** — Write a minimal user-space program in hand-coded x86_64 assembly
that calls `write(1, "Hello from user space!\n", 23)` then `exit(0)` using
the `SYSCALL` instruction directly.  Embed it as an ELF in the kernel test
suite and run it with `proc_exec_elf()`.

**8-B2** — Add `SYS_getuid` (number 102) that returns `g_current_proc->uid`.
Add it to the dispatch table and write a test.

### Intermediate

**8-I1** — Implement the `fixup` table for `copy_from_user` / `copy_to_user`
so that a bad user pointer returns `-EFAULT` instead of crashing the kernel.
The page-fault handler needs to check if `frame->rip` is inside the copy
routines and jump to the recovery path.

**8-I2** — Add `SYS_nanosleep` (number 35): `nanosleep(struct timespec *req, ...)`.
Parse the `tv_sec` and `tv_nsec` fields (copied from user) and call
`thread_sleep(ms)`.  Test by sleeping 100 ms between two `write()` calls
and checking the serial timestamps.

### Advanced

**8-A1** — Implement user-space signal delivery.  When `proc_signal_deliver()`
finds a user-mode handler, build a **signal frame** on the user stack:
push the interrupted `syscall_frame_t`, push a trampoline that calls
`SYS_rt_sigreturn`, and redirect `frame->rcx` (SYSRET target) to the handler.
When the handler returns, the trampoline calls `rt_sigreturn` which restores
the original frame.

**8-A2** — Implement `SYS_clone` (number 56) as a generalisation of `fork`:
support `CLONE_VM` (shared address space — threading) and `CLONE_FILES`
(shared FD table).  This is the foundation for a user-space thread library.

---

## 7. Milestone Checklist

- [ ] `syscall_init()` writes STAR/LSTAR/FMASK/EFER MSRs correctly
- [ ] Handwritten user ELF calls `write(1, ...)` and output appears on serial
- [ ] `fork()` returns correct PIDs in parent and child
- [ ] `exit(42)` / `wait4(-1, ...)` round-trip: parent receives `wstatus` encoding 42
- [ ] `brk(0)` returns current heap break; `brk(new)` maps new pages
- [ ] `mmap(MAP_ANON)` returns a writable zeroed region
- [ ] `kill(pid, SIGTERM)` terminates the target process
- [ ] `sigaction(SIGINT, handler, ...)` records the handler in the PCB
- [ ] `access_ok` rejects kernel-space pointers from user syscalls

---

## Further Reading

- Intel SDM Vol. 2B — `SYSCALL` / `SYSRET` instruction reference
- AMD64 Architecture Programmer's Manual Vol. 2 — Section 6.1 (SYSCALL/SYSRET)
- Linux kernel source: `arch/x86/entry/entry_64.S` — the real syscall entry stub
- *Linux System Programming* — Robert Love, Chapter 11 (Signals)
