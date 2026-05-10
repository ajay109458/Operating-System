#include "mm/vmm.h"
#include "mm/pmm.h"
#include "core/panic.h"
#include "core/printk.h"
#include "core/string.h"

/* Virtual Memory Manager
 *
 * Manages the 4-level x86_64 page table hierarchy:
 *   CR3 → PML4 (9 bits) → PDPT (9 bits) → PD (9 bits) → PT (9 bits) → offset (12 bits)
 *
 * All page table physical addresses are accessed through their identity-mapped
 * or higher-half virtual addresses (since we identity-map the first 4GB during boot).
 */

/* Convert physical address → virtual address for page table access.
 * During early boot the first 4GB is identity-mapped, so phys == virt. */
static inline pte_t *phys_to_virt_pt(paddr_t phys) {
    return (pte_t *)(uintptr_t)phys;   /* identity-mapped in early boot */
}

/* Extract 9-bit index for each page table level from a virtual address */
#define PML4_IDX(vaddr)  (((vaddr) >> 39) & 0x1FFUL)
#define PDPT_IDX(vaddr)  (((vaddr) >> 30) & 0x1FFUL)
#define PD_IDX(vaddr)    (((vaddr) >> 21) & 0x1FFUL)
#define PT_IDX(vaddr)    (((vaddr) >> 12) & 0x1FFUL)

/* Get or create a page table level, allocating pages from PMM as needed */
static pte_t *get_or_create_table(pte_t *parent, size_t idx, uint64_t flags) {
    if (parent[idx] & PTE_PRESENT) {
        return phys_to_virt_pt(PTE_PHYS(parent[idx]));
    }
    paddr_t new_page = pmm_alloc_page();
    memset(phys_to_virt_pt(new_page), 0, PAGE_SIZE);
    parent[idx] = new_page | flags | PTE_PRESENT | PTE_WRITABLE;
    return phys_to_virt_pt(new_page);
}

void vmm_init(void) {
    /* The bootloader (Stage 2) already set up identity-mapped page tables.
     * We reuse CR3 and later enhance it for the higher-half kernel mapping. */
    printk(KERN_DEBUG "VMM: using CR3=0x%016x\n", vmm_current_cr3());
}

int vmm_map(vaddr_t virt, paddr_t phys, uint64_t flags) {
    ASSERT((virt & (PAGE_SIZE - 1)) == 0);
    ASSERT((phys & (PAGE_SIZE - 1)) == 0);

    paddr_t cr3 = vmm_current_cr3();
    pte_t *pml4 = phys_to_virt_pt(cr3 & PTE_ADDR_MASK);

    pte_t *pdpt = get_or_create_table(pml4, PML4_IDX(virt), PTE_WRITABLE | PTE_USER);
    pte_t *pd   = get_or_create_table(pdpt, PDPT_IDX(virt), PTE_WRITABLE | PTE_USER);
    pte_t *pt   = get_or_create_table(pd,   PD_IDX(virt),   PTE_WRITABLE | PTE_USER);

    if (pt[PT_IDX(virt)] & PTE_PRESENT) {
        /* Remap — unmap old first */
        pt[PT_IDX(virt)] = 0;
        vmm_flush_tlb(virt);
    }

    pt[PT_IDX(virt)] = (phys & PTE_ADDR_MASK) | flags | PTE_PRESENT;
    vmm_flush_tlb(virt);
    return 0;
}

int vmm_unmap(vaddr_t virt) {
    ASSERT((virt & (PAGE_SIZE - 1)) == 0);

    paddr_t cr3 = vmm_current_cr3();
    pte_t *pml4 = phys_to_virt_pt(cr3 & PTE_ADDR_MASK);

    if (!(pml4[PML4_IDX(virt)] & PTE_PRESENT)) return -1;
    pte_t *pdpt = phys_to_virt_pt(PTE_PHYS(pml4[PML4_IDX(virt)]));

    if (!(pdpt[PDPT_IDX(virt)] & PTE_PRESENT)) return -1;
    pte_t *pd = phys_to_virt_pt(PTE_PHYS(pdpt[PDPT_IDX(virt)]));

    if (!(pd[PD_IDX(virt)] & PTE_PRESENT)) return -1;
    pte_t *pt = phys_to_virt_pt(PTE_PHYS(pd[PD_IDX(virt)]));

    pt[PT_IDX(virt)] = 0;
    vmm_flush_tlb(virt);
    return 0;
}

paddr_t vmm_virt_to_phys(vaddr_t virt) {
    paddr_t cr3 = vmm_current_cr3();
    pte_t *pml4 = phys_to_virt_pt(cr3 & PTE_ADDR_MASK);

    if (!(pml4[PML4_IDX(virt)] & PTE_PRESENT)) return 0;
    pte_t *pdpt = phys_to_virt_pt(PTE_PHYS(pml4[PML4_IDX(virt)]));

    if (!(pdpt[PDPT_IDX(virt)] & PTE_PRESENT)) return 0;
    if (pdpt[PDPT_IDX(virt)] & PTE_HUGE)
        return PTE_PHYS(pdpt[PDPT_IDX(virt)]) + (virt & 0x3FFFFFFF);

    pte_t *pd = phys_to_virt_pt(PTE_PHYS(pdpt[PDPT_IDX(virt)]));

    if (!(pd[PD_IDX(virt)] & PTE_PRESENT)) return 0;
    if (pd[PD_IDX(virt)] & PTE_HUGE)
        return PTE_PHYS(pd[PD_IDX(virt)]) + (virt & 0x1FFFFF);

    pte_t *pt = phys_to_virt_pt(PTE_PHYS(pd[PD_IDX(virt)]));
    if (!(pt[PT_IDX(virt)] & PTE_PRESENT)) return 0;

    return PTE_PHYS(pt[PT_IDX(virt)]) + (virt & (PAGE_SIZE - 1));
}

void vmm_flush_tlb(vaddr_t virt) {
    __asm__ volatile ("invlpg (%0)" :: "r"(virt) : "memory");
}

void vmm_flush_tlb_all(void) {
    paddr_t cr3;
    __asm__ volatile (
        "mov %%cr3, %0\n"
        "mov %0, %%cr3\n"
        : "=r"(cr3) :: "memory"
    );
}

void vmm_switch_cr3(paddr_t pml4_phys) {
    __asm__ volatile ("mov %0, %%cr3" :: "r"(pml4_phys) : "memory");
}

paddr_t vmm_current_cr3(void) {
    paddr_t cr3;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    return cr3;
}

paddr_t vmm_new_address_space(void) {
    paddr_t pml4_phys = pmm_alloc_page();
    memset(phys_to_virt_pt(pml4_phys), 0, PAGE_SIZE);

    /* Copy the kernel's higher-half mappings into the new space.
     * The top 256 PML4 entries (indices 256–511) belong to the kernel. */
    paddr_t current_cr3 = vmm_current_cr3() & PTE_ADDR_MASK;
    pte_t  *curr_pml4   = phys_to_virt_pt(current_cr3);
    pte_t  *new_pml4    = phys_to_virt_pt(pml4_phys);

    for (int i = 256; i < 512; i++) {
        new_pml4[i] = curr_pml4[i];
    }
    return pml4_phys;
}
