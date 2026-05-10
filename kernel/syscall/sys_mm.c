#include "syscall/syscall.h"
#include "proc/process.h"
#include "mm/vmm.h"
#include "mm/pmm.h"
#include "core/printk.h"

/* ── mmap flags and prot (Linux-compatible subset) ───────────────────────── */
#define PROT_NONE   0
#define PROT_READ   1
#define PROT_WRITE  2
#define PROT_EXEC   4

#define MAP_SHARED   0x01
#define MAP_PRIVATE  0x02
#define MAP_ANON     0x20
#define MAP_FIXED    0x10

/* ── brk (SYS_brk = 12) ─────────────────────────────────────────────────── *
 *   void *brk(void *addr)
 *   RDI = new break address (0 = query current break)
 *   Returns the new (or current) break address.  On failure returns the
 *   unmodified current break (POSIX-compatible error signalling for brk).
 *
 *   The heap grows upward from brk_start.  We map one page at a time as
 *   the break is advanced.
 */
int64_t sys_brk(syscall_frame_t *f) {
    process_t *proc = g_current_proc;
    if (!proc) return -22;

    vaddr_t new_brk = (vaddr_t)f->rdi;

    /* Query: return current break */
    if (new_brk == 0) return (int64_t)proc->brk;

    /* Validate: must not go below brk_start */
    if (new_brk < proc->brk_start) return (int64_t)proc->brk;

    /* Hard limit: 256 MB heap per process */
    vaddr_t heap_limit = proc->brk_start + (256UL << 20);
    if (new_brk > heap_limit) return (int64_t)proc->brk;

    vaddr_t old_brk = proc->brk;

    if (new_brk > old_brk) {
        /* Expand: map new pages */
        vaddr_t map_start = PAGE_ALIGN_UP(old_brk);
        vaddr_t map_end   = PAGE_ALIGN_UP(new_brk);
        for (vaddr_t va = map_start; va < map_end; va += PAGE_SIZE) {
            paddr_t pa = pmm_alloc_page();
            if (!pa) return (int64_t)proc->brk;   /* OOM — return old break */
            /* Zero the page (BSS / new heap memory must be zeroed) */
            __builtin_memset((void *)(uintptr_t)pa, 0, PAGE_SIZE);
            vmm_map(va, pa, PTE_PRESENT | PTE_WRITABLE | PTE_USER | PTE_NX);
        }
    } else if (new_brk < old_brk) {
        /* Shrink: unmap pages (simplified — just update brk; full unmap Phase 9) */
    }

    proc->brk = new_brk;
    return (int64_t)new_brk;
}

/* ── mmap (SYS_mmap = 9) ─────────────────────────────────────────────────── *
 *   void *mmap(void *addr, size_t length, int prot, int flags, int fd, off_t off)
 *   RDI=addr, RSI=length, RDX=prot, R10=flags, R8=fd, R9=offset
 *
 *   Only MAP_ANON|MAP_PRIVATE is supported (anonymous private mappings).
 *   File-backed mmap returns -ENOSYS until the VFS is ready.
 */
int64_t sys_mmap(syscall_frame_t *f) {
    vaddr_t hint   = (vaddr_t)f->rdi;
    size_t  length = (size_t)f->rsi;
    int     prot   = (int)(int64_t)f->rdx;
    int     flags  = (int)(int64_t)f->r10;
    int     fd     = (int)(int64_t)f->r8;

    (void)f->r9;   /* offset — ignored for anon */

    if (length == 0) return -22;

    /* Only support anonymous private mappings for now */
    if (!(flags & MAP_ANON)) return -38;   /* -ENOSYS */
    if (fd != -1)            return -38;

    /* Round up to page boundary */
    size_t pages = (length + PAGE_SIZE - 1) / PAGE_SIZE;

    /* Build PTE flags from prot */
    uint64_t pte_flags = PTE_PRESENT | PTE_USER;
    if (prot & PROT_WRITE) pte_flags |= PTE_WRITABLE;
    if (!(prot & PROT_EXEC)) pte_flags |= PTE_NX;

    /* Find a free VA range.  Simplified: place after the current brk. */
    process_t *proc = g_current_proc;
    if (!proc) return -22;

    /* Use a fixed mmap area above the heap (2GB base, grows up) */
    static vaddr_t mmap_cursor = 0x000040000000;   /* 1 GB */
    if (hint && !(flags & MAP_FIXED)) hint = 0;    /* ignore non-fixed hints */

    vaddr_t base = mmap_cursor;
    mmap_cursor += pages * PAGE_SIZE;

    for (size_t i = 0; i < pages; i++) {
        paddr_t pa = pmm_alloc_page();
        if (!pa) return -12;   /* -ENOMEM */
        __builtin_memset((void *)(uintptr_t)pa, 0, PAGE_SIZE);
        vmm_map(base + i * PAGE_SIZE, pa, pte_flags);
    }

    return (int64_t)base;
}

/* ── munmap (SYS_munmap = 11) ────────────────────────────────────────────── *
 *   int munmap(void *addr, size_t length)
 *   Stub — full implementation deferred to Phase 9.
 */
int64_t sys_munmap(syscall_frame_t *f) {
    (void)f;
    /* For now, leak the pages (process exit reclaims everything anyway). */
    return 0;
}
