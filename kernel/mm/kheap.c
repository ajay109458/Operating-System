#include "mm/kheap.h"
#include "mm/pmm.h"
#include "mm/vmm.h"
#include "core/panic.h"
#include "core/printk.h"
#include "core/string.h"

/* Kernel Heap — First-Fit Free List Allocator
 *
 * The heap grows from KHEAP_START upward by mapping pages from the PMM.
 * Each allocation has a header storing size and a magic canary for
 * double-free / corruption detection.
 *
 * Layout of each block:
 *   [block_header_t][user data...]
 *
 * Free blocks are threaded into a singly-linked free list.
 */

#define KHEAP_START  UINT64_C(0xFFFFFFFF90000000)   /* 256MB heap virtual region */
#define KHEAP_MAX    UINT64_C(0xFFFFFFFFC0000000)   /* 768MB limit */

#define HEAP_MAGIC_USED  0xDEADBEEFCAFEBABEULL
#define HEAP_MAGIC_FREE  0xFEEDFACEDEADC0DEULL

#define ALIGN_ALLOC  16     /* minimum allocation alignment */

typedef struct block_header {
    uint64_t            magic;
    size_t              size;        /* user-visible size (excluding header) */
    bool                free;
    struct block_header *next;       /* free list link */
    struct block_header *next_phys;  /* physical adjacency link (for coalescing) */
} block_header_t;

static block_header_t *free_list   = NULL;
static vaddr_t         heap_top    = KHEAP_START;
static size_t          heap_used   = 0;
static size_t          heap_mapped = 0;

static block_header_t *expand_heap(size_t min_size) {
    size_t need = ALIGN_UP(sizeof(block_header_t) + min_size, PAGE_SIZE);
    if (heap_top + need > KHEAP_MAX) {
        PANIC("kheap: heap exhausted (max %lu MB)",
              (KHEAP_MAX - KHEAP_START) >> 20);
    }

    /* Map new pages */
    for (size_t off = 0; off < need; off += PAGE_SIZE) {
        paddr_t phys = pmm_alloc_page();
        vmm_map(heap_top + off, phys, VMM_FLAGS_KERNEL_RW);
    }

    block_header_t *blk = (block_header_t *)heap_top;
    blk->magic      = HEAP_MAGIC_FREE;
    blk->size       = need - sizeof(block_header_t);
    blk->free       = true;
    blk->next       = free_list;
    blk->next_phys  = NULL;
    free_list       = blk;

    heap_top    += need;
    heap_mapped += need;
    return blk;
}

void kheap_init(void) {
    heap_top    = KHEAP_START;
    heap_mapped = 0;
    heap_used   = 0;
    free_list   = NULL;
    /* Pre-map 64KB to prime the heap */
    expand_heap(65536);
    printk(KERN_DEBUG "kheap: initialized at 0x%016x\n", KHEAP_START);
}

void *kmalloc(size_t size) {
    if (size == 0) return NULL;
    size = ALIGN_UP(size, ALIGN_ALLOC);

    /* First-fit search */
    block_header_t **pp = &free_list;
    while (*pp) {
        block_header_t *blk = *pp;
        if (blk->magic != HEAP_MAGIC_FREE) {
            PANIC("kheap: corrupt free-list node at %p (magic=0x%016x)",
                  blk, blk->magic);
        }
        if (blk->free && blk->size >= size) {
            /* Split if remainder is large enough */
            if (blk->size >= size + sizeof(block_header_t) + ALIGN_ALLOC) {
                block_header_t *rest =
                    (block_header_t *)((uint8_t *)blk + sizeof(block_header_t) + size);
                rest->magic     = HEAP_MAGIC_FREE;
                rest->size      = blk->size - size - sizeof(block_header_t);
                rest->free      = true;
                rest->next      = blk->next;
                rest->next_phys = blk->next_phys;
                blk->next_phys  = rest;
                blk->size       = size;
                *pp = rest;
            } else {
                *pp = blk->next;
            }
            blk->magic = HEAP_MAGIC_USED;
            blk->free  = false;
            heap_used += blk->size;
            return (void *)((uint8_t *)blk + sizeof(block_header_t));
        }
        pp = &blk->next;
    }

    /* No fit — expand heap */
    expand_heap(size);
    return kmalloc(size);   /* retry */
}

void *kmalloc_aligned(size_t size, size_t align) {
    if (align <= ALIGN_ALLOC) return kmalloc(size);

    /* Over-allocate to guarantee alignment after the header */
    void *raw = kmalloc(size + align);
    uintptr_t addr = (uintptr_t)raw;
    uintptr_t aligned = ALIGN_UP(addr, align);
    if (aligned != addr) {
        /* Store adjustment in the byte before the returned pointer */
        ((uint8_t *)aligned)[-1] = (uint8_t)(aligned - addr);
    }
    return (void *)aligned;
}

void *kcalloc(size_t count, size_t size) {
    size_t total = count * size;
    void *p = kmalloc(total);
    if (p) memset(p, 0, total);
    return p;
}

void *krealloc(void *ptr, size_t new_size) {
    if (!ptr) return kmalloc(new_size);
    if (new_size == 0) { kfree(ptr); return NULL; }

    block_header_t *blk = (block_header_t *)((uint8_t *)ptr - sizeof(block_header_t));
    if (blk->magic != HEAP_MAGIC_USED) {
        PANIC("krealloc: bad pointer %p (magic=0x%016x)", ptr, blk->magic);
    }

    if (blk->size >= new_size) return ptr;   /* existing block is large enough */

    void *new_ptr = kmalloc(new_size);
    memcpy(new_ptr, ptr, blk->size);
    kfree(ptr);
    return new_ptr;
}

void kfree(void *ptr) {
    if (!ptr) return;

    block_header_t *blk = (block_header_t *)((uint8_t *)ptr - sizeof(block_header_t));

    if (blk->magic == HEAP_MAGIC_FREE) {
        PANIC("kfree: double-free detected at %p", ptr);
    }
    if (blk->magic != HEAP_MAGIC_USED) {
        PANIC("kfree: corrupt block at %p (magic=0x%016x)", ptr, blk->magic);
    }

    heap_used -= blk->size;
    blk->magic = HEAP_MAGIC_FREE;
    blk->free  = true;
    blk->next  = free_list;
    free_list  = blk;
}

size_t kheap_used(void)  { return heap_used;   }
size_t kheap_total(void) { return heap_mapped; }

void kheap_print_stats(void) {
    printk(KERN_INFO "kheap: used=%zu KB, mapped=%zu KB, free=%zu KB\n",
           heap_used   >> 10,
           heap_mapped >> 10,
           (heap_mapped - heap_used) >> 10);
}
