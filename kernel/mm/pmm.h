#ifndef _NOVOS_PMM_H_
#define _NOVOS_PMM_H_

#include "novos.h"
#include "core/multiboot2.h"

#define PMM_BLOCK_SIZE  PAGE_SIZE   /* one block = one 4KB page frame */

void     pmm_init(mb2_parsed_t *mb2);
paddr_t  pmm_alloc_page(void);
paddr_t  pmm_alloc_pages(size_t count);
void     pmm_free_page(paddr_t addr);
void     pmm_free_pages(paddr_t addr, size_t count);
void     pmm_mark_used(paddr_t addr, size_t page_count);
void     pmm_mark_free(paddr_t addr, size_t page_count);

size_t   pmm_total_pages(void);
size_t   pmm_free_pages(void);
size_t   pmm_used_pages(void);

void     pmm_print_stats(void);

#endif /* _NOVOS_PMM_H_ */
