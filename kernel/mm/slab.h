#ifndef _NOVOS_SLAB_H_
#define _NOVOS_SLAB_H_

#include "novos.h"

/* Slab allocator for fixed-size kernel objects.
 *
 * Why: kmalloc() has per-allocation header overhead and can fragment.
 * For kernel objects of a known size (task_struct, inode, dentry...),
 * a slab cache pre-allocates a pool and serves objects with zero fragmentation.
 *
 * Usage:
 *   slab_cache_t *task_cache = slab_create("task_struct", sizeof(task_struct_t), 0);
 *   task_struct_t *t = slab_alloc(task_cache);
 *   ...
 *   slab_free(task_cache, t);
 *   slab_destroy(task_cache);
 */

#define SLAB_MAX_NAME  32
#define SLAB_OBJECTS_PER_SLAB  32   /* objects per backing page group */

typedef struct slab_cache slab_cache_t;

slab_cache_t *slab_create(const char *name, size_t obj_size, size_t align);
void         *slab_alloc(slab_cache_t *cache);
void          slab_free(slab_cache_t *cache, void *obj);
void          slab_destroy(slab_cache_t *cache);
void          slab_print_stats(slab_cache_t *cache);

#endif /* _NOVOS_SLAB_H_ */
