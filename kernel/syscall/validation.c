#include "syscall/syscall.h"
#include "proc/process.h"
#include "core/printk.h"
#include "core/panic.h"

/* ── User-space address validation ───────────────────────────────────────── *
 *
 * In NovOS, user space occupies virtual addresses 0 through USER_SPACE_END.
 * The kernel lives in the upper half (>= KERNEL_VIRT_BASE = 0xFFFFFFFF80000000).
 *
 * access_ok prevents user programs from passing kernel pointers to syscalls
 * and tricking the kernel into reading/writing its own data structures.
 *
 * Note: a real OS also catches hardware page-fault exceptions during copy
 * operations to handle unmapped user pages gracefully.  For NovOS Phase 8
 * we do a simple range check; the page-fault handler (exceptions.c) will
 * catch any actual bad accesses and return -EFAULT via a setjmp/longjmp-
 * style mechanism (Phase 9 extension).
 */

#define USER_SPACE_END  0x00007FFFFFFFFFFF   /* top of user address space */

bool access_ok(const void __user *uaddr, size_t len) {
    uintptr_t start = (uintptr_t)uaddr;
    uintptr_t end   = start + len;

    /* Overflow check */
    if (end < start) return false;

    /* Must be entirely below the kernel boundary */
    return (end <= USER_SPACE_END + 1);
}

int copy_from_user(void *kdst, const void __user *usrc, size_t n) {
    if (!access_ok(usrc, n)) return -14;   /* -EFAULT */
    /* Single-CPU, single address space: direct copy is safe once range is OK. */
    __builtin_memcpy(kdst, usrc, n);
    return 0;
}

int copy_to_user(void __user *udst, const void *ksrc, size_t n) {
    if (!access_ok(udst, n)) return -14;   /* -EFAULT */
    __builtin_memcpy(udst, ksrc, n);
    return 0;
}

/* ── SYSCALL MSR initialisation ──────────────────────────────────────────── */

extern void syscall_init_asm(void);   /* defined in syscall_stubs.asm */

void syscall_init(void) {
    syscall_init_asm();
    printk(KERN_INFO "syscall: SYSCALL/SYSRET enabled (LSTAR wired to entry).\n");
}
