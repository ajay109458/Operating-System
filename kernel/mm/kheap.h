#ifndef _NOVOS_KHEAP_H_
#define _NOVOS_KHEAP_H_

#include "novos.h"

void  kheap_init(void);
void *kmalloc(size_t size);
void *kmalloc_aligned(size_t size, size_t align);
void *kcalloc(size_t count, size_t size);
void *krealloc(void *ptr, size_t new_size);
void  kfree(void *ptr);

size_t kheap_used(void);
size_t kheap_total(void);
void   kheap_print_stats(void);

/* Convenience: zero-initialized allocation */
#define kzalloc(sz)  kcalloc(1, (sz))

#endif /* _NOVOS_KHEAP_H_ */
