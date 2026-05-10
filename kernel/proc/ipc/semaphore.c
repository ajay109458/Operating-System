#include "proc/ipc/semaphore.h"
#include "core/panic.h"

void sem_down(semaphore_t *sem) {
    uint64_t rflags = irq_save();

    while (sem->count == 0) {
        /* IRQs are disabled here, so no concurrent sem_up can fire between
         * the check and the block.  wq_wait re-enables IRQs before sleeping
         * and re-disables them on return, keeping the loop invariant. */
        wait_node_t node;
        wq_wait(&sem->waiters, &node, &rflags);
    }

    sem->count--;
    irq_restore(rflags);
}

bool sem_try_down(semaphore_t *sem) {
    uint64_t rflags = irq_save();
    bool ok = (sem->count > 0);
    if (ok) sem->count--;
    irq_restore(rflags);
    return ok;
}

void sem_up(semaphore_t *sem) {
    uint64_t rflags = irq_save();
    sem->count++;
    /* Wake exactly one waiter (if any).  That thread will retry sem_down
     * from the top of its loop — if multiple waiters raced, only the one
     * that actually decrements count succeeds; the others re-block. */
    wq_wake_one(&sem->waiters);
    irq_restore(rflags);
}
