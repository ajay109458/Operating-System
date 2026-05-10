#ifndef _NOVOS_MUTEX_H_
#define _NOVOS_MUTEX_H_

#include "novos.h"
#include "proc/ipc/waitqueue.h"

/* Non-recursive mutex with simplified priority inheritance.
 *
 * Invariant: owner != NULL  ↔  mutex is held.
 *
 * Priority inheritance (simplified single-level):
 *   When thread A blocks on a mutex held by thread B, if A's mlfq_level
 *   is higher priority (lower number) than B's, we promote B's mlfq_level
 *   to 0 (the highest MLFQ queue) so the scheduler stops demoting it and
 *   lets it run to completion faster.  B's original level is saved and
 *   restored on unlock.
 *
 *   Limitation: only one level of inheritance (no chaining).  Transitive
 *   inheritance (A blocks B which blocks C) is not implemented.
 *
 * This mutex is NOT recursive — a thread that calls mutex_lock while
 * already holding the same mutex will deadlock.
 */
typedef struct {
    thread_t    *owner;             /* NULL = unlocked */
    int          owner_saved_level; /* owner's mlfq_level before any boost */
    wait_queue_t waiters;
} mutex_t;

/* Initialize mutex to unlocked state. */
static ALWAYS_INLINE void mutex_init(mutex_t *m) {
    m->owner             = NULL;
    m->owner_saved_level = 0;
    wq_init(&m->waiters);
}

/* Acquire the mutex, blocking if it is already held. */
void mutex_lock(mutex_t *m);

/* Non-blocking acquire.  Returns true if the lock was acquired. */
bool mutex_try_lock(mutex_t *m);

/* Release the mutex.  The calling thread must be the current owner. */
void mutex_unlock(mutex_t *m);

/* Internal: unlock without touching IRQ state.  Used by condvar_wait to
 * atomically release the mutex while already inside an irq_save region. */
void _mutex_unlock_irqdisabled(mutex_t *m);

#endif /* _NOVOS_MUTEX_H_ */
