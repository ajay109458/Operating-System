#include "proc/ipc/mutex.h"
#include "core/panic.h"

void mutex_lock(mutex_t *m) {
    uint64_t rflags = irq_save();

    while (m->owner != NULL) {
        /* Simplified priority inheritance: if the waiting thread has a
         * higher-priority MLFQ level (lower number) than the owner, promote
         * the owner to level 0 so the scheduler keeps it running. */
        if (g_current_thread->mlfq_level < m->owner->mlfq_level) {
            /* Save the original level only on the first promotion. */
            if (m->owner->mlfq_level > m->owner_saved_level)
                m->owner_saved_level = m->owner->mlfq_level;
            m->owner->mlfq_level = 0;
        }

        wait_node_t node;
        wq_wait(&m->waiters, &node, &rflags);
    }

    m->owner             = g_current_thread;
    m->owner_saved_level = g_current_thread->mlfq_level;
    irq_restore(rflags);
}

bool mutex_try_lock(mutex_t *m) {
    uint64_t rflags = irq_save();
    bool ok = (m->owner == NULL);
    if (ok) {
        m->owner             = g_current_thread;
        m->owner_saved_level = g_current_thread->mlfq_level;
    }
    irq_restore(rflags);
    return ok;
}

/* Used internally by condvar_wait — IRQs already disabled by caller. */
void _mutex_unlock_irqdisabled(mutex_t *m) {
    ASSERT(m->owner == g_current_thread);
    /* Restore any priority boost we may have given to the former owner. */
    m->owner->mlfq_level = m->owner_saved_level;
    m->owner             = NULL;
    wq_wake_one(&m->waiters);   /* hand off to one blocked acquirer */
}

void mutex_unlock(mutex_t *m) {
    uint64_t rflags = irq_save();
    _mutex_unlock_irqdisabled(m);
    irq_restore(rflags);
}
