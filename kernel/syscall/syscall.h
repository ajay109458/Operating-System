#ifndef _NOVOS_SYSCALL_H_
#define _NOVOS_SYSCALL_H_

#include "novos.h"

/* ── Linux-compatible syscall numbers (x86_64 ABI) ──────────────────────── *
 *
 * NovOS uses the same syscall numbers as Linux x86_64 so that existing
 * build tools, libc headers, and documentation apply without translation.
 *
 * Calling convention (SYSCALL instruction, System V AMD64 ABI):
 *   RDI = arg1, RSI = arg2, RDX = arg3, R10 = arg4, R8 = arg5, R9 = arg6
 *   RAX = syscall number (in) / return value (out)
 *   RCX = saved RIP (clobbered by SYSCALL)
 *   R11 = saved RFLAGS (clobbered by SYSCALL)
 *
 * On error, the kernel returns a negative errno value (e.g., -22 = -EINVAL).
 * The C library converts this to errno + return -1.
 */

#define SYS_read        0
#define SYS_write       1
#define SYS_open        2
#define SYS_close       3
#define SYS_mmap        9
#define SYS_munmap      11
#define SYS_brk         12
#define SYS_rt_sigaction    13
#define SYS_rt_sigprocmask  14
#define SYS_rt_sigreturn    15
#define SYS_ioctl       16
#define SYS_fork        57
#define SYS_execve      59
#define SYS_exit        60
#define SYS_wait4       61
#define SYS_kill        62
#define SYS_getpid      39
#define SYS_getppid     110
#define SYS_pipe        22
#define SYS_dup         32
#define SYS_dup2        33

/* Total number of implemented syscalls (table size) */
#define NSYSCALLS       256

/* Frame pushed by syscall_entry.asm before calling syscall_dispatch */
typedef struct {
    /* Callee-saved registers (saved by entry stub) */
    uint64_t r15, r14, r13, r12;
    uint64_t rbp, rbx;
    /* Arguments and syscall number */
    uint64_t r11;    /* RFLAGS at SYSCALL time (SYSCALL saves here) */
    uint64_t r10;    /* arg4 */
    uint64_t r9;     /* arg5 (unused by most syscalls) */
    uint64_t r8;     /* arg6 (unused by most syscalls) */
    uint64_t rax;    /* syscall number (in) / return value (out) */
    uint64_t rcx;    /* return RIP saved by SYSCALL */
    uint64_t rdx;    /* arg3 */
    uint64_t rsi;    /* arg2 */
    uint64_t rdi;    /* arg1 */
    uint64_t rsp;    /* user RSP (saved separately) */
} syscall_frame_t;

/* ── Kernel API ──────────────────────────────────────────────────────────── */

/* Called from syscall_entry.asm; dispatches to the correct handler. */
int64_t syscall_dispatch(syscall_frame_t *frame);

/* Install the SYSCALL/SYSRET MSRs; called once during boot. */
void    syscall_init(void);

/* copy_from_user / copy_to_user:
 *   Safely read from / write to user-space addresses.
 *   Returns 0 on success, -14 (-EFAULT) if the access would fault. */
int copy_from_user(void *kdst, const void __user *usrc, size_t n);
int copy_to_user(void __user *udst, const void *ksrc, size_t n);

/* Validate that the range [uaddr, uaddr+len) is fully inside user space. */
bool access_ok(const void __user *uaddr, size_t len);

/* Mark a pointer as a user-space address for annotation purposes. */
#define __user

#endif /* _NOVOS_SYSCALL_H_ */
