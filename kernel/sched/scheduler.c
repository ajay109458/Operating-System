#include "sched/scheduler.h"
#include "mm/kheap.h"
#include "core/panic.h"
#include "core/printk.h"
#include "core/string.h"
#include "arch/x86_64/pit.h"

/* Scheduler — Round-Robin with MLFQ support
 *
 * Data structures:
 *   run_queues[MLFQ_LEVELS]: circular linked lists, one per MLFQ level
 *   g_current_thread: the thread currently running on this CPU
 *   g_idle_thread: special thread that runs when nothing else is ready
 *
 * Scheduling decision:
 *   1. Check if current thread has used its time slice.
 *   2. If so, move to next level (MLFQ demotion).
 *   3. Pick highest-priority non-empty queue.
 *   4. If all queues empty, run idle.
 */

thread_t *g_current_thread = NULL;
static thread_t *g_idle_thread  = NULL;
static uint64_t  g_next_tid     = 1;
static sched_algo_t g_algo      = SCHED_MLFQ;

/* Run queues: run_queues[0] = highest priority, [MLFQ_LEVELS-1] = lowest */
static thread_t *run_queues[MLFQ_LEVELS];
static size_t    queue_size[MLFQ_LEVELS];

/* Time slices per MLFQ level (in ticks, assuming 1000Hz PIT):
 * Level 0: 10ms, Level 1: 20ms, Level 2: 40ms, Level 3: 80ms */
static const uint32_t mlfq_slices[MLFQ_LEVELS] = {10, 20, 40, 80};

/* Boost period: every 500 ticks, all threads are moved to level 0.
 * Prevents starvation of CPU-bound threads. */
#define MLFQ_BOOST_INTERVAL  500
static uint64_t last_boost_tick = 0;

/* switch_context: defined in context_switch.asm */
extern void switch_context(cpu_context_t *from, cpu_context_t *to);

/* ── Queue operations ────────────────────────────────────────────────────── */

static void enqueue(thread_t *t) {
    int level = t->mlfq_level;
    t->next = run_queues[level];
    run_queues[level] = t;
    queue_size[level]++;
    t->state = THREAD_RUNNABLE;
}

static thread_t *dequeue_best(void) {
    for (int i = 0; i < MLFQ_LEVELS; i++) {
        if (run_queues[i]) {
            /* Dequeue tail (FIFO within level) — walk the list */
            thread_t **pp = &run_queues[i];
            while ((*pp)->next) pp = &(*pp)->next;
            thread_t *t = *pp;
            *pp = NULL;
            queue_size[i]--;
            return t;
        }
    }
    return NULL;
}

/* ── Idle thread ─────────────────────────────────────────────────────────── */

static void idle_fn(void *arg) {
    (void)arg;
    for (;;) {
        __asm__ volatile ("sti; hlt; cli");   /* wait for next interrupt */
    }
}

/* ── Thread stack setup ───────────────────────────────────────────────────── */

static void thread_entry_trampoline(void);

static void setup_thread_stack(thread_t *t, void (*fn)(void *), void *arg) {
    /* Push a fake return address (thread_entry_trampoline) and the
     * function + argument on the new stack. When switch_context restores
     * this thread for the first time, it will jump to thread_entry_trampoline
     * which calls fn(arg) and then thread_exit(0). */
    uint64_t *stack_top = (uint64_t *)((uint8_t *)t->stack_base + t->stack_size);

    /* Align to 16 bytes - 8 (simulating the state after a CALL) */
    stack_top = (uint64_t *)((uintptr_t)stack_top & ~0xF);
    stack_top--;

    /* Push arg, fn, and the trampoline's "return address" */
    *(--stack_top) = (uint64_t)arg;
    *(--stack_top) = (uint64_t)fn;
    *(--stack_top) = 0;   /* fake return address — should never be used */

    /* cpu_context_t: set RSP and RIP */
    t->context.rsp = (uint64_t)stack_top;
    t->context.rip = (uint64_t)thread_entry_trampoline;
    t->context.rbp = 0;
    t->context.rbx = 0;
    t->context.r12 = 0; t->context.r13 = 0;
    t->context.r14 = 0; t->context.r15 = 0;
}

/* Called when a new thread starts for the first time */
static void thread_entry_trampoline(void) {
    /* Stack layout (set up by setup_thread_stack):
     *   [rsp+0] = 0 (fake return address already consumed)
     *   [rsp+8] = fn
     *   [rsp+16] = arg
     * We read fn and arg from the stack then call fn(arg). */
    void (*fn)(void *);
    void *arg;
    __asm__ volatile (
        "pop %0\n"    /* consume fake return addr (already at rsp) */
        "pop %0\n"    /* fn */
        "pop %1\n"    /* arg */
        : "=r"(fn), "=r"(arg)
    );
    fn(arg);
    thread_exit(0);
}

/* ── Public API ──────────────────────────────────────────────────────────── */

void scheduler_init(void) {
    memset(run_queues, 0, sizeof(run_queues));
    memset(queue_size, 0, sizeof(queue_size));

    /* Create idle thread (runs when nothing else is ready) */
    g_idle_thread = kthread_create("idle", idle_fn, NULL, SCHED_MIN_PRIORITY);
    /* Don't enqueue idle — we pick it explicitly when queues are empty */

    /* Create a "main" thread representing the current execution context.
     * Its stack is already set up by the bootloader. */
    thread_t *main_t = (thread_t *)kzalloc(sizeof(thread_t));
    main_t->tid       = g_next_tid++;
    strncpy(main_t->name, "kernel_main", sizeof(main_t->name) - 1);
    main_t->state     = THREAD_RUNNING;
    main_t->priority  = SCHED_DEFAULT_PRIO;
    main_t->mlfq_level= 0;
    main_t->time_slice= mlfq_slices[0];

    g_current_thread = main_t;

    printk(KERN_INFO "Scheduler initialized (MLFQ, %d levels, PIT 1000Hz)\n",
           MLFQ_LEVELS);
}

void sched_set_algo(sched_algo_t algo) {
    g_algo = algo;
}

/* Called from PIT IRQ (every 1ms) — must be fast */
void scheduler_tick(void) {
    if (!g_current_thread) return;

    g_current_thread->time_used++;

    /* Starvation prevention: boost all threads to level 0 periodically */
    if (g_pit_ticks - last_boost_tick >= MLFQ_BOOST_INTERVAL) {
        for (int i = 1; i < MLFQ_LEVELS; i++) {
            thread_t *t = run_queues[i];
            while (t) {
                thread_t *next = t->next;
                t->mlfq_level = 0;
                t->time_slice = mlfq_slices[0];
                enqueue(t);
                t = next;
            }
            run_queues[i] = NULL;
            queue_size[i] = 0;
        }
        last_boost_tick = g_pit_ticks;
    }

    /* Decrement time slice — if expired, schedule a context switch */
    if (g_current_thread->time_slice > 0) {
        g_current_thread->time_slice--;
    }

    if (g_current_thread->time_slice == 0) {
        schedule();
    }
}

void schedule(void) {
    if (!g_current_thread) return;

    thread_t *prev = g_current_thread;

    /* Demote current thread in MLFQ if it exhausted its slice */
    if (prev->state == THREAD_RUNNING) {
        if (prev != g_idle_thread) {
            int next_level = MIN(prev->mlfq_level + 1, MLFQ_LEVELS - 1);
            prev->mlfq_level  = next_level;
            prev->time_slice  = mlfq_slices[next_level];
            enqueue(prev);   /* re-queue at the lower level */
        }
    }

    /* Pick the next thread to run */
    thread_t *next = dequeue_best();
    if (!next) {
        next = g_idle_thread;   /* nothing to run — use idle */
    }

    if (next == prev) return;   /* no switch needed */

    next->state = THREAD_RUNNING;
    g_current_thread = next;

    switch_context(&prev->context, &next->context);
    /* Execution resumes here in 'prev' when it's scheduled again */
}

void thread_yield(void) {
    if (g_current_thread) {
        g_current_thread->time_slice = 0;
    }
    schedule();
}

void thread_sleep(uint64_t ms) {
    if (!g_current_thread) return;
    g_current_thread->sleep_until = g_pit_ticks + (ms * g_pit_hz / 1000);
    g_current_thread->state = THREAD_SLEEPING;
    schedule();
}

void thread_block(void) {
    if (!g_current_thread) return;
    g_current_thread->state = THREAD_BLOCKED;
    schedule();
}

void thread_unblock(thread_t *t) {
    if (!t || t->state == THREAD_RUNNABLE || t->state == THREAD_RUNNING) return;
    t->mlfq_level = 0;              /* wake up at highest priority */
    t->time_slice = mlfq_slices[0];
    enqueue(t);
}

void thread_exit(int code) {
    if (!g_current_thread) return;
    g_current_thread->state     = THREAD_ZOMBIE;
    g_current_thread->exit_code = code;
    schedule();
    /* Does not return */
    for (;;) __asm__ volatile ("hlt");
}

thread_t *kthread_create(const char *name, void (*fn)(void *), void *arg, int priority) {
    thread_t *t = (thread_t *)kzalloc(sizeof(thread_t));
    if (!t) PANIC("kthread_create: out of memory");

    t->tid        = g_next_tid++;
    t->priority   = CLAMP(priority, SCHED_MIN_PRIORITY, SCHED_MAX_PRIORITY);
    t->mlfq_level = 0;
    t->time_slice = mlfq_slices[0];
    t->stack_size = 65536;   /* 64KB kernel thread stack */
    t->stack_base = kmalloc(t->stack_size);
    if (!t->stack_base) PANIC("kthread_create: stack alloc failed");

    strncpy(t->name, name ? name : "kthread", sizeof(t->name) - 1);
    setup_thread_stack(t, fn, arg);

    enqueue(t);   /* make it runnable immediately */
    printk(KERN_DEBUG "kthread: created '%s' TID=%lu\n", t->name, t->tid);
    return t;
}

void kthread_join(thread_t *t) {
    if (!t) return;
    while (t->state != THREAD_ZOMBIE && t->state != THREAD_DEAD) {
        thread_yield();
    }
}

void sched_print_stats(void) {
    printk(KERN_INFO "Scheduler stats (MLFQ):\n");
    for (int i = 0; i < MLFQ_LEVELS; i++) {
        printk("  Level %d: %zu threads, slice=%u ticks\n",
               i, queue_size[i], mlfq_slices[i]);
    }
    if (g_current_thread) {
        printk("  Current: TID=%lu '%s' (level=%d, ticks_used=%u)\n",
               g_current_thread->tid, g_current_thread->name,
               g_current_thread->mlfq_level, g_current_thread->time_used);
    }
}
