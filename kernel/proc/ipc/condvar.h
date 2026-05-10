#ifndef _NOVOS_CONDVAR_H_
#define _NOVOS_CONDVAR_H_

#include "novos.h"
#include "proc/ipc/waitqueue.h"
#include "proc/ipc/mutex.h"

/* Condition variable (Mesa-style monitor).
 *
 * A condvar is always used together with a mutex.  The canonical pattern:
 *
 *   // Producer
 *   mutex_lock(&m);
 *   enqueue(item);
 *   condvar_signal(&cv);      // wake one consumer
 *   mutex_unlock(&m);
 *
 *   // Consumer
 *   mutex_lock(&m);
 *   while (queue_empty())     // ← always loop, never 'if'
 *       condvar_wait(&cv, &m);
 *   item = dequeue();
 *   mutex_unlock(&m);
 *
 * Mesa vs. Hoare semantics:
 *   NovOS uses Mesa semantics: the signalled thread is made runnable but
 *   does not immediately preempt the signaller.  By the time the consumer
 *   re-acquires the mutex, the condition may have changed again — which is
 *   why callers must re-test the predicate in a while loop.
 *
 * condvar_wait atomically:
 *   1. Adds the calling thread to the condvar's wait queue.
 *   2. Sets the thread state to BLOCKED.
 *   3. Releases the associated mutex (while step 1-2 are atomic w.r.t. IRQs).
 *   4. Calls schedule() — another thread runs.
 *   5. On return: re-acquires the mutex before returning to the caller.
 */
typedef struct {
    wait_queue_t waiters;
} condvar_t;

static ALWAYS_INLINE void condvar_init(condvar_t *cv) {
    wq_init(&cv->waiters);
}

/* Atomically release 'm' and block.  On return, 'm' is held again.
 * The calling thread MUST own 'm'. */
void condvar_wait(condvar_t *cv, mutex_t *m);

/* Wake exactly one thread waiting on this condvar.
 * The calling thread should hold 'm' when calling this. */
void condvar_signal(condvar_t *cv);

/* Wake all threads waiting on this condvar.
 * The calling thread should hold 'm' when calling this. */
void condvar_broadcast(condvar_t *cv);

#endif /* _NOVOS_CONDVAR_H_ */
