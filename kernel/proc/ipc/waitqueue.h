#ifndef _NOVOS_WAITQUEUE_H_
#define _NOVOS_WAITQUEUE_H_

#include "novos.h"
#include "sched/scheduler.h"

/* ── IRQ save/restore ─────────────────────────────────────────────────────── *
 *
 * Single-CPU NovOS uses CLI/STI to protect shared data structures from the
 * PIT interrupt (the only source of preemption in kernel mode).
 *
 * irq_save  — atomically save RFLAGS and disable interrupts.
 * irq_restore — restore RFLAGS (re-enables interrupts if they were enabled).
 */

static ALWAYS_INLINE uint64_t irq_save(void) {
    uint64_t rflags;
    __asm__ volatile ("pushfq; pop %0; cli" : "=r"(rflags) :: "memory");
    return rflags;
}

static ALWAYS_INLINE void irq_restore(uint64_t rflags) {
    __asm__ volatile ("push %0; popfq" :: "r"(rflags) : "memory");
}

/* ── Wait queue ───────────────────────────────────────────────────────────── *
 *
 * A wait_node_t is stack-allocated by the sleeping thread itself.
 * It is valid only while that thread is blocked — no heap allocation needed.
 *
 * Layout: LIFO stack (new waiters prepended to head).  wq_wake_one removes
 * the head; wq_wake_all drains the entire list.
 *
 * Callers must hold IRQs disabled (via irq_save) around all wait-queue ops.
 */

typedef struct wait_node {
    thread_t        *thread;
    struct wait_node *next;
} wait_node_t;

typedef struct {
    wait_node_t *head;
} wait_queue_t;

static ALWAYS_INLINE void wq_init(wait_queue_t *wq) {
    wq->head = NULL;
}

/* Prepend current thread's node.  IRQs must be disabled. */
static ALWAYS_INLINE void wq_add(wait_queue_t *wq, wait_node_t *node) {
    node->thread = g_current_thread;
    node->next   = wq->head;
    wq->head     = node;
}

/* Remove a specific node.  Returns true if found.  IRQs must be disabled. */
static ALWAYS_INLINE bool wq_remove(wait_queue_t *wq, wait_node_t *node) {
    wait_node_t **pp = &wq->head;
    while (*pp) {
        if (*pp == node) { *pp = node->next; node->next = NULL; return true; }
        pp = &(*pp)->next;
    }
    return false;
}

/* Remove and wake the head waiter.  IRQs must be disabled. */
static ALWAYS_INLINE void wq_wake_one(wait_queue_t *wq) {
    if (!wq->head) return;
    wait_node_t *node = wq->head;
    wq->head = node->next;
    node->next = NULL;
    thread_unblock(node->thread);
}

/* Remove and wake all waiters.  IRQs must be disabled. */
static ALWAYS_INLINE void wq_wake_all(wait_queue_t *wq) {
    while (wq->head) {
        wait_node_t *node = wq->head;
        wq->head = node->next;
        node->next = NULL;
        thread_unblock(node->thread);
    }
}

/* ── wq_wait — the core blocking primitive ────────────────────────────────── *
 *
 * Atomically:
 *   1. Add current thread's stack node to wq.
 *   2. Set thread state to BLOCKED (so schedule() won't re-enqueue us).
 *   3. Re-enable interrupts — any concurrent wakeup now finds us BLOCKED and
 *      calls thread_unblock(), which enqueues us at mlfq level 0.
 *   4. Call schedule() — switches to another thread.
 *   5. On return (we've been woken): re-disable interrupts for the caller's
 *      next condition check.
 *   6. Defensively remove our node (wq_wake_all may have already removed it;
 *      wq_remove is a no-op if the node is not in the list).
 *
 * Usage:
 *   uint64_t rflags = irq_save();
 *   while (condition_not_met) {
 *       wait_node_t node;
 *       wq_wait(&wq, &node, &rflags);   // sleeps; returns with IRQs disabled
 *   }
 *   // ... critical section ...
 *   irq_restore(rflags);
 */
static ALWAYS_INLINE void wq_wait(wait_queue_t *wq, wait_node_t *node,
                                   uint64_t *rflags) {
    wq_add(wq, node);
    g_current_thread->state = THREAD_BLOCKED;
    irq_restore(*rflags);    /* step 3: enable IRQs before sleeping */
    schedule();              /* step 4: yield; returns when unblocked */
    *rflags = irq_save();    /* step 5: re-disable for caller's loop */
    wq_remove(wq, node);     /* step 6: defensive cleanup */
}

#endif /* _NOVOS_WAITQUEUE_H_ */
