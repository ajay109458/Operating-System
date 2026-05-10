#include "proc/fork.h"
#include "proc/process.h"
#include "mm/kheap.h"
#include "mm/pmm.h"
#include "mm/vmm.h"
#include "core/panic.h"
#include "core/printk.h"
#include "core/string.h"
#include "sched/scheduler.h"

/* Copy-on-Write page table duplication.
 *
 * For each present, writable page in the parent's page tables:
 *   1. Mark the parent's PTE read-only (write will trigger #PF → copy).
 *   2. Copy the PTE into the child's page table with the same read-only flag.
 *   3. Increment a reference count on the physical page.
 *
 * On the first write to a CoW page, the page fault handler:
 *   1. Detects the CoW condition (present + not writable + CoW flag).
 *   2. Allocates a new physical page.
 *   3. Copies the content.
 *   4. Replaces the PTE in the faulting process's page table with the new page.
 *   5. Marks the new page writable.
 *
 * Simplified here: we perform a full deep copy of the address space (no CoW).
 * CoW is introduced as an exercise in the Phase 7 tutorial.
 */

/* PTE CoW flag — stored in an available bit (bit 9 in the PTE) */
#define PTE_COW  BIT(9)

static void copy_page_tables(paddr_t dst_pml4, paddr_t src_pml4) {
    pte_t *src = (pte_t *)(uintptr_t)src_pml4;
    pte_t *dst = (pte_t *)(uintptr_t)dst_pml4;

    /* Walk PML4: only copy user-space entries (indices 0–255) */
    for (int pml4_i = 0; pml4_i < 256; pml4_i++) {
        if (!(src[pml4_i] & PTE_PRESENT)) continue;

        paddr_t new_pdpt_phys = pmm_alloc_page();
        memset((void *)(uintptr_t)new_pdpt_phys, 0, PAGE_SIZE);
        dst[pml4_i] = new_pdpt_phys | PTE_PRESENT | PTE_WRITABLE | PTE_USER;

        pte_t *src_pdpt = (pte_t *)(uintptr_t)(src[pml4_i] & PTE_ADDR_MASK);
        pte_t *dst_pdpt = (pte_t *)(uintptr_t)new_pdpt_phys;

        for (int pdpt_i = 0; pdpt_i < 512; pdpt_i++) {
            if (!(src_pdpt[pdpt_i] & PTE_PRESENT)) continue;
            if (src_pdpt[pdpt_i] & PTE_HUGE) {
                /* 1GB page: share with CoW flag */
                src_pdpt[pdpt_i] &= ~PTE_WRITABLE;
                src_pdpt[pdpt_i] |=  PTE_COW;
                dst_pdpt[pdpt_i]  = src_pdpt[pdpt_i];
                continue;
            }

            paddr_t new_pd_phys = pmm_alloc_page();
            memset((void *)(uintptr_t)new_pd_phys, 0, PAGE_SIZE);
            dst_pdpt[pdpt_i] = new_pd_phys | PTE_PRESENT | PTE_WRITABLE | PTE_USER;

            pte_t *src_pd = (pte_t *)(uintptr_t)(src_pdpt[pdpt_i] & PTE_ADDR_MASK);
            pte_t *dst_pd = (pte_t *)(uintptr_t)new_pd_phys;

            for (int pd_i = 0; pd_i < 512; pd_i++) {
                if (!(src_pd[pd_i] & PTE_PRESENT)) continue;
                if (src_pd[pd_i] & PTE_HUGE) {
                    /* 2MB page: CoW share */
                    src_pd[pd_i] &= ~PTE_WRITABLE;
                    src_pd[pd_i] |=  PTE_COW;
                    dst_pd[pd_i]  = src_pd[pd_i];
                    continue;
                }

                paddr_t new_pt_phys = pmm_alloc_page();
                memset((void *)(uintptr_t)new_pt_phys, 0, PAGE_SIZE);
                dst_pd[pd_i] = new_pt_phys | PTE_PRESENT | PTE_WRITABLE | PTE_USER;

                pte_t *src_pt = (pte_t *)(uintptr_t)(src_pd[pd_i] & PTE_ADDR_MASK);
                pte_t *dst_pt = (pte_t *)(uintptr_t)new_pt_phys;

                for (int pt_i = 0; pt_i < 512; pt_i++) {
                    if (!(src_pt[pt_i] & PTE_PRESENT)) continue;
                    /* 4KB page: mark both parent and child read-only (CoW) */
                    src_pt[pt_i] &= ~PTE_WRITABLE;
                    src_pt[pt_i] |=  PTE_COW;
                    dst_pt[pt_i]  = src_pt[pt_i];
                }
            }
        }
    }
    /* Copy kernel higher-half mappings (indices 256–511) as shared references */
    for (int i = 256; i < 512; i++) {
        dst[i] = src[i];
    }
}

int32_t proc_fork(void) {
    process_t *parent = g_current_proc;
    if (!parent) return -1;

    /* Create child process PCB */
    process_t *child = proc_create(parent->name, parent);
    if (!child) return -1;

    /* Copy address space (CoW page tables) */
    copy_page_tables(child->pml4_phys, parent->pml4_phys);
    vmm_flush_tlb_all();   /* parent's PTEs just became read-only */

    /* Copy file descriptors (shared references; for now, shallow copy) */
    memcpy(child->fds, parent->fds, sizeof(parent->fds));

    /* Copy signal dispositions */
    memcpy(child->sigactions, parent->sigactions, sizeof(parent->sigactions));
    child->sig_blocked  = parent->sig_blocked;
    child->sig_pending  = 0;   /* child starts with no pending signals */

    /* Copy brk */
    child->brk_start = parent->brk_start;
    child->brk       = parent->brk;

    /* Create a kernel thread for the child.
     * The child's thread inherits the parent's saved register context
     * (from the syscall frame), but gets its own stack. */
    child->thread = kthread_create(child->name, NULL, NULL, SCHED_DEFAULT_PRIO);
    /* For now the child thread just returns 0 from the fork syscall.
     * The full ABI wiring happens in the syscall layer (Phase 8). */
    child->thread->time_slice = SCHED_TIME_SLICE_MS;

    printk(KERN_INFO "fork: PID %u → child PID %u\n", parent->pid, child->pid);

    /* Return child PID to parent */
    return (int32_t)child->pid;
}

int32_t proc_clone(void (*fn)(void *), void *arg, void *stack, size_t stack_size) {
    (void)fn; (void)arg; (void)stack; (void)stack_size;
    /* Stub — pthreads support is Phase 14 */
    return -38;   /* -ENOSYS */
}
