#include "proc/ipc/condvar.h"
#include "core/panic.h"

void condvar_wait(condvar_t *cv, mutex_t *m) {
    /* The critical invariant: the add-to-wait-queue, state-change, and
     * mutex-release must all happen atomically with respect to interrupts.
     *
     * Without this atomicity, a condvar_signal that arrives after we check
     * the predicate but before we block would be silently lost, leaving us
     * sleeping forever.
     *
     * Protocol (single-CPU: IRQ disable is sufficient for atomicity):
     *   CLI → add to queue → set BLOCKED → unlock mutex → STI → schedule()
     *   ← ... sleeping until condvar_signal/broadcast calls thread_unblock ...
     *   → re-acquire mutex → return to caller.
     */

    uint64_t rflags = irq_save();   /* ── critical section starts ── */

    /* Step 1: add ourselves to the condvar's wait queue. */
    wait_node_t node;
    wq_add(&cv->waiters, &node);

    /* Step 2: mark ourselves as blocked — schedule() will not re-enqueue us. */
    g_current_thread->state = THREAD_BLOCKED;

    /* Step 3: release the mutex while still under irq_save.
     * _mutex_unlock_irqdisabled: sets owner=NULL, restores priority, wakes
     * one mutex waiter — all without touching the IRQ flag. */
    _mutex_unlock_irqdisabled(m);

    /* Step 4: re-enable interrupts, then yield to the scheduler.
     * Any signal that arrives between irq_restore and schedule() finds us
     * BLOCKED, calls thread_unblock, and re-enqueues us — so schedule()
     * will pick us up on the very next decision. */
    irq_restore(rflags);            /* ── critical section ends ── */
    schedule();

    /* Step 5: we've been woken (by condvar_signal/broadcast).
     * Re-acquire the mutex before returning — the caller expects to hold it. */
    mutex_lock(m);

    /* Defensive: if wq_wake_one/all already removed our node this is a no-op;
     * if we were woken via wq_wake_all the node was also removed, so this is
     * always safe (wq_remove handles the "not found" case). */
    rflags = irq_save();
    wq_remove(&cv->waiters, &node);
    irq_restore(rflags);
}

void condvar_signal(condvar_t *cv) {
    /* Wake exactly one waiter (Mesa: signaller keeps running, waiter
     * re-contends for the mutex before it can observe the new state). */
    uint64_t rflags = irq_save();
    wq_wake_one(&cv->waiters);
    irq_restore(rflags);
}

void condvar_broadcast(condvar_t *cv) {
    /* Wake all waiters.  Each will re-acquire the mutex one at a time;
     * all will re-test the predicate due to the while-loop convention. */
    uint64_t rflags = irq_save();
    wq_wake_all(&cv->waiters);
    irq_restore(rflags);
}
