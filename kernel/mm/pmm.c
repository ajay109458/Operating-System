#include "mm/pmm.h"
#include "core/panic.h"
#include "core/printk.h"
#include "core/string.h"

/* Physical Memory Manager — Bitmap Allocator
 *
 * One bit per 4KB page frame. 0 = free, 1 = used.
 * The bitmap itself is placed in the first available region of physical RAM
 * above 1MB (where the kernel is loaded).
 *
 * A 512MB memory bitmap = 512MB / 4KB / 8 bits = 16384 bytes = 16KB.
 * So the bitmap overhead is tiny.
 */

#define PMM_MAX_PAGES  (1UL << 20)   /* supports up to 4GB (1M pages × 4KB) */
#define BITMAP_WORDS   (PMM_MAX_PAGES / 64)

static uint64_t bitmap[BITMAP_WORDS];  /* placed in .bss — zero-initialized */
static size_t pmm_total;
static size_t pmm_free;
static size_t pmm_last_search;         /* hint: start of last successful search */

/* ── Bit manipulation helpers ────────────────────────────────────────────── */

static inline void bit_set(size_t bit) {
    bitmap[bit / 64] |= (UINT64_C(1) << (bit % 64));
}

static inline void bit_clr(size_t bit) {
    bitmap[bit / 64] &= ~(UINT64_C(1) << (bit % 64));
}

static inline bool bit_test(size_t bit) {
    return !!(bitmap[bit / 64] & (UINT64_C(1) << (bit % 64)));
}

/* ── Public API ──────────────────────────────────────────────────────────── */

void pmm_mark_used(paddr_t addr, size_t page_count) {
    size_t start = addr / PAGE_SIZE;
    for (size_t i = 0; i < page_count; i++) {
        if (!bit_test(start + i)) {
            bit_set(start + i);
            if (pmm_free > 0) pmm_free--;
        }
    }
}

void pmm_mark_free(paddr_t addr, size_t page_count) {
    size_t start = addr / PAGE_SIZE;
    for (size_t i = 0; i < page_count; i++) {
        if (bit_test(start + i)) {
            bit_clr(start + i);
            pmm_free++;
        }
    }
}

void pmm_init(mb2_parsed_t *mb2) {
    /* Start with everything marked used (bitmap is already 0xFF… we set all bits) */
    memset(bitmap, 0xFF, sizeof(bitmap));
    pmm_total = 0;
    pmm_free  = 0;

    /* Mark usable regions as free */
    for (uint32_t i = 0; i < mb2->count; i++) {
        mmap_region_t *r = &mb2->regions[i];
        if (r->type != MB2_MMAP_AVAILABLE) continue;

        paddr_t base = ALIGN_UP(r->base, PAGE_SIZE);
        uint64_t end = r->base + r->length;
        if (end <= base) continue;

        size_t pages = (end - base) / PAGE_SIZE;
        pmm_total += pages;
        pmm_mark_free(base, pages);
    }

    /* Reserve the first 1MB (BIOS, IVT, VGA, BDA, ROM) */
    pmm_mark_used(0, 256);   /* 256 × 4KB = 1MB */

    /* Reserve where the kernel is loaded (1MB – kernel_end).
     * __kernel_end is defined in the linker script.
     * We convert from virtual to physical. */
    extern char __kernel_end[];
    paddr_t kernel_phys_end = VIRT_TO_PHYS((vaddr_t)__kernel_end);
    pmm_mark_used(KERNEL_PHYS_BASE, PAGE_ALIGN_UP(kernel_phys_end - KERNEL_PHYS_BASE) / PAGE_SIZE);

    pmm_last_search = 0;

    printk(KERN_DEBUG "PMM: bitmap at %p, total=%zu pages (%zu MB)\n",
           bitmap, pmm_total, pmm_total * PAGE_SIZE >> 20);
}

paddr_t pmm_alloc_page(void) {
    /* Linear scan with hint — O(n) worst case, O(1) amortized in normal use */
    size_t start = pmm_last_search;

    for (size_t attempt = 0; attempt < BITMAP_WORDS; attempt++) {
        size_t idx = (start + attempt) % BITMAP_WORDS;
        if (bitmap[idx] == UINT64_MAX) continue;   /* all 64 bits set — skip */

        /* Find first free bit in this word */
        uint64_t word = ~bitmap[idx];               /* free bits are now 1 */
        int bit = __builtin_ctzll(word);             /* index of first free bit */
        size_t page = idx * 64 + (size_t)bit;

        if (page >= pmm_total) continue;

        bit_set(page);
        pmm_free--;
        pmm_last_search = idx;
        return (paddr_t)(page * PAGE_SIZE);
    }

    kernel_panic("pmm_alloc_page: out of physical memory (%zu free pages)", pmm_free);
}

paddr_t pmm_alloc_pages(size_t count) {
    if (count == 0) return 0;
    if (count == 1) return pmm_alloc_page();

    /* Find `count` consecutive free pages */
    size_t run = 0, start_page = 0;
    for (size_t i = 0; i < pmm_total; i++) {
        if (!bit_test(i)) {
            if (run == 0) start_page = i;
            run++;
            if (run == count) {
                for (size_t j = 0; j < count; j++) {
                    bit_set(start_page + j);
                }
                pmm_free -= count;
                return (paddr_t)(start_page * PAGE_SIZE);
            }
        } else {
            run = 0;
        }
    }

    kernel_panic("pmm_alloc_pages(%zu): not enough contiguous physical pages", count);
}

void pmm_free_page(paddr_t addr) {
    ASSERT((addr & (PAGE_SIZE - 1)) == 0);
    size_t page = addr / PAGE_SIZE;
    ASSERT(page < pmm_total);

    if (!bit_test(page)) {
        PANIC("pmm_free_page: double free at 0x%016x", addr);
    }
    bit_clr(page);
    pmm_free++;
    if (page / 64 < pmm_last_search) {
        pmm_last_search = page / 64;   /* update hint to improve next alloc */
    }
}

void pmm_free_pages(paddr_t addr, size_t count) {
    for (size_t i = 0; i < count; i++) {
        pmm_free_page(addr + i * PAGE_SIZE);
    }
}

size_t pmm_total_pages(void) { return pmm_total; }
size_t pmm_free_pages(void)  { return pmm_free;  }
size_t pmm_used_pages(void)  { return pmm_total - pmm_free; }

void pmm_print_stats(void) {
    printk(KERN_INFO "PMM: total=%zu MB, used=%zu MB, free=%zu MB\n",
           pmm_total * PAGE_SIZE >> 20,
           pmm_used_pages() * PAGE_SIZE >> 20,
           pmm_free_pages()  * PAGE_SIZE >> 20);
}
