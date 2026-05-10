#ifndef _NOVOS_SEMAPHORE_H_
#define _NOVOS_SEMAPHORE_H_

#include "novos.h"
#include "proc/ipc/waitqueue.h"

/* Counting semaphore (Dijkstra P/V semaphore).
 *
 * Invariant: count >= 0.
 *
 *   sem_down (P): if count > 0, decrement and return.
 *                 if count == 0, block until another thread calls sem_up.
 *
 *   sem_up   (V): increment count; if threads are waiting, wake exactly one.
 *
 * Initializing with count = 1 gives a binary semaphore (not recursive).
 * Initializing with count = N limits a resource pool to N concurrent users.
 */
typedef struct {
    int          count;
    wait_queue_t waiters;
} semaphore_t;

/* Initialize to 'initial_count'. Must be >= 0. */
static ALWAYS_INLINE void sem_init(semaphore_t *sem, int initial_count) {
    ASSERT(initial_count >= 0);
    sem->count = initial_count;
    wq_init(&sem->waiters);
}

/* P() — decrement, blocking if count == 0. */
void sem_down(semaphore_t *sem);

/* P() — non-blocking attempt.  Returns true and decrements if count > 0,
 * returns false immediately if count == 0. */
bool sem_try_down(semaphore_t *sem);

/* V() — increment count and wake one waiter if any. */
void sem_up(semaphore_t *sem);

/* Snapshot of current count.  May be stale by the time the caller acts on it. */
static ALWAYS_INLINE int sem_count(const semaphore_t *sem) {
    return sem->count;
}

#endif /* _NOVOS_SEMAPHORE_H_ */
