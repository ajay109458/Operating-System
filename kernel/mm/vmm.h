#ifndef _NOVOS_VMM_H_
#define _NOVOS_VMM_H_

#include "novos.h"

/* Page table entry flags */
#define PTE_PRESENT   BIT(0)
#define PTE_WRITABLE  BIT(1)
#define PTE_USER      BIT(2)
#define PTE_WT        BIT(3)    /* write-through */
#define PTE_NC        BIT(4)    /* no-cache */
#define PTE_ACCESSED  BIT(5)
#define PTE_DIRTY     BIT(6)
#define PTE_HUGE      BIT(7)    /* 2MB page in PD, 1GB page in PDPT */
#define PTE_GLOBAL    BIT(8)
#define PTE_NX        BIT(63)   /* No-Execute (requires EFER.NXE=1) */

#define PTE_ADDR_MASK  UINT64_C(0x000FFFFFFFFFF000)

/* Extract the physical address from a page table entry */
#define PTE_PHYS(e)   ((paddr_t)((e) & PTE_ADDR_MASK))

/* Standard flags for kernel read/write mapping */
#define VMM_FLAGS_KERNEL_RW   (PTE_PRESENT | PTE_WRITABLE | PTE_NX)
#define VMM_FLAGS_KERNEL_CODE (PTE_PRESENT)
#define VMM_FLAGS_USER_RW     (PTE_PRESENT | PTE_WRITABLE | PTE_USER | PTE_NX)

void     vmm_init(void);
int      vmm_map(vaddr_t virt, paddr_t phys, uint64_t flags);
int      vmm_unmap(vaddr_t virt);
paddr_t  vmm_virt_to_phys(vaddr_t virt);
void     vmm_flush_tlb(vaddr_t virt);
void     vmm_flush_tlb_all(void);

/* Switch page tables (load CR3) */
void     vmm_switch_cr3(paddr_t pml4_phys);
paddr_t  vmm_current_cr3(void);

/* Allocate a new empty page table (PML4) */
paddr_t  vmm_new_address_space(void);

#endif /* _NOVOS_VMM_H_ */
