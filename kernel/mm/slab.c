#include "mm/slab.h"
#include "mm/kheap.h"
#include "core/panic.h"
#include "core/printk.h"
#include "core/string.h"

/* Slab cache implementation.
 *
 * Each cache manages a linked list of "slabs". Each slab is a group of
 * `SLAB_OBJECTS_PER_SLAB` objects backed by kmalloc memory.
 * Free objects within a slab are tracked with a bitmap.
 */

typedef struct slab {
    struct slab *next;
    size_t       free_count;
    uint32_t     free_bitmap;               /* bit=1 means free */
    uint8_t      data[];                    /* object data follows */
} slab_t;

struct slab_cache {
    char         name[SLAB_MAX_NAME];
    size_t       obj_size;                  /* aligned object size */
    size_t       obj_align;
    slab_t      *slabs_free;               /* slabs with free objects */
    slab_t      *slabs_full;               /* completely full slabs */
    size_t       total_allocated;
    size_t       total_freed;
};

static slab_t *slab_new(slab_cache_t *cache) {
    size_t slab_size = sizeof(slab_t) + cache->obj_size * SLAB_OBJECTS_PER_SLAB;
    slab_t *s = (slab_t *)kmalloc(slab_size);
    if (!s) PANIC("slab: out of memory allocating slab for '%s'", cache->name);

    memset(s, 0, slab_size);
    s->free_count  = SLAB_OBJECTS_PER_SLAB;
    /* Set all bits free — we use first N bits (N = SLAB_OBJECTS_PER_SLAB) */
    s->free_bitmap = (SLAB_OBJECTS_PER_SLAB < 32)
                     ? (uint32_t)((1U << SLAB_OBJECTS_PER_SLAB) - 1)
                     : 0xFFFFFFFFU;
    s->next        = NULL;
    return s;
}

slab_cache_t *slab_create(const char *name, size_t obj_size, size_t align) {
    if (align == 0) align = sizeof(void *);
    obj_size = ALIGN_UP(obj_size, align);

    slab_cache_t *cache = (slab_cache_t *)kmalloc(sizeof(slab_cache_t));
    if (!cache) PANIC("slab_create: kmalloc failed");

    memset(cache, 0, sizeof(*cache));
    strncpy(cache->name, name, SLAB_MAX_NAME - 1);
    cache->obj_size  = obj_size;
    cache->obj_align = align;
    cache->slabs_free = slab_new(cache);

    printk(KERN_DEBUG "slab: created cache '%s' obj_size=%zu\n", name, obj_size);
    return cache;
}

void *slab_alloc(slab_cache_t *cache) {
    if (!cache->slabs_free) {
        /* All slabs full — allocate a new one */
        slab_t *s = slab_new(cache);
        s->next = cache->slabs_free;
        cache->slabs_free = s;
    }

    slab_t *slab = cache->slabs_free;
    ASSERT(slab->free_count > 0);

    /* Find first free bit */
    int bit = __builtin_ctz(slab->free_bitmap);
    slab->free_bitmap &= ~(1U << bit);
    slab->free_count--;

    cache->total_allocated++;

    void *obj = slab->data + bit * cache->obj_size;
    memset(obj, 0, cache->obj_size);    /* zero-initialize for safety */

    if (slab->free_count == 0) {
        /* Move to full list */
        cache->slabs_free = slab->next;
        slab->next = cache->slabs_full;
        cache->slabs_full = slab;
    }
    return obj;
}

void slab_free(slab_cache_t *cache, void *obj) {
    /* Find which slab contains this object */
    slab_t **pp = &cache->slabs_full;
    slab_t *slab = NULL;
    bool    was_full = false;

    /* Search full slabs first (most likely location for a freed object) */
    while (*pp) {
        uint8_t *start = (*pp)->data;
        uint8_t *end   = start + cache->obj_size * SLAB_OBJECTS_PER_SLAB;
        if ((uint8_t *)obj >= start && (uint8_t *)obj < end) {
            slab = *pp;
            *pp = slab->next;
            was_full = true;
            break;
        }
        pp = &(*pp)->next;
    }

    if (!slab) {
        /* Search free slabs */
        pp = &cache->slabs_free;
        while (*pp) {
            uint8_t *start = (*pp)->data;
            uint8_t *end   = start + cache->obj_size * SLAB_OBJECTS_PER_SLAB;
            if ((uint8_t *)obj >= start && (uint8_t *)obj < end) {
                slab = *pp;
                break;
            }
            pp = &(*pp)->next;
        }
    }

    if (!slab) {
        PANIC("slab_free: object %p not found in cache '%s'", obj, cache->name);
    }

    /* Mark the slot as free */
    size_t idx = ((uint8_t *)obj - slab->data) / cache->obj_size;
    ASSERT(idx < SLAB_OBJECTS_PER_SLAB);

    if (slab->free_bitmap & (1U << idx)) {
        PANIC("slab_free: double-free in cache '%s' at %p", cache->name, obj);
    }

    /* Poison the object to catch use-after-free */
    memset(obj, 0xCC, cache->obj_size);

    slab->free_bitmap |= (1U << idx);
    slab->free_count++;
    cache->total_freed++;

    if (was_full) {
        /* Move back to free list */
        slab->next = cache->slabs_free;
        cache->slabs_free = slab;
    }
}

void slab_destroy(slab_cache_t *cache) {
    for (slab_t *s = cache->slabs_free; s; ) {
        slab_t *next = s->next;
        kfree(s);
        s = next;
    }
    for (slab_t *s = cache->slabs_full; s; ) {
        slab_t *next = s->next;
        kfree(s);
        s = next;
    }
    kfree(cache);
}

void slab_print_stats(slab_cache_t *cache) {
    size_t free_slabs = 0, full_slabs = 0;
    for (slab_t *s = cache->slabs_free; s; s = s->next) free_slabs++;
    for (slab_t *s = cache->slabs_full; s; s = s->next) full_slabs++;

    printk(KERN_INFO "slab '%s': obj_size=%zu, free_slabs=%zu, full_slabs=%zu, "
                     "alloc=%zu, freed=%zu\n",
           cache->name, cache->obj_size, free_slabs, full_slabs,
           cache->total_allocated, cache->total_freed);
}
