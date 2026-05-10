#ifndef _NOVOS_SCHEDULER_H_
#define _NOVOS_SCHEDULER_H_

#include "novos.h"

/* Thread states */
typedef enum {
    THREAD_RUNNING  = 0,    /* currently on a CPU */
    THREAD_RUNNABLE = 1,    /* ready to run, on a run queue */
    THREAD_BLOCKED  = 2,    /* waiting for an event */
    THREAD_SLEEPING = 3,    /* sleeping until a timer fires */
    THREAD_ZOMBIE   = 4,    /* exited, waiting for join */
    THREAD_DEAD     = 5,    /* fully cleaned up */
} thread_state_t;

/* Scheduler algorithms */
typedef enum {
    SCHED_RR       = 0,     /* Round-Robin (default) */
    SCHED_PRIORITY = 1,     /* Static priority */
    SCHED_MLFQ    = 2,      /* Multi-Level Feedback Queue */
} sched_algo_t;

#define SCHED_MIN_PRIORITY  1
#define SCHED_MAX_PRIORITY  32
#define SCHED_DEFAULT_PRIO  16
#define SCHED_TIME_SLICE_MS 10
#define MLFQ_LEVELS         4

/* Saved CPU context for context switching */
typedef struct {
    /* Callee-saved registers (System V AMD64 ABI) */
    uint64_t rbp, rbx;
    uint64_t r12, r13, r14, r15;
    /* Instruction and stack pointers */
    uint64_t rip;
    uint64_t rsp;
} cpu_context_t;

/* Thread control block */
typedef struct thread {
    uint64_t        tid;
    char            name[32];
    thread_state_t  state;
    int             priority;           /* 1=lowest, 32=highest */
    int             mlfq_level;         /* current MLFQ queue level */
    uint32_t        time_slice;         /* remaining ticks in current quantum */
    uint32_t        time_used;          /* total ticks this thread has run */
    uint64_t        sleep_until;        /* tick to wake up at (if SLEEPING) */
    cpu_context_t   context;
    void           *stack_base;
    size_t          stack_size;
    struct thread  *next;               /* run queue link */
    int             exit_code;
} thread_t;

extern thread_t *g_current_thread;

void        scheduler_init(void);
void        scheduler_tick(void);         /* called from PIT IRQ handler */
void        schedule(void);               /* yield CPU to next runnable thread */
void        thread_yield(void);
void        thread_sleep(uint64_t ms);
void        thread_block(void);
void        thread_unblock(thread_t *t);
void        thread_exit(int code);

thread_t   *kthread_create(const char *name, void (*fn)(void *), void *arg,
                            int priority);
void        kthread_join(thread_t *t);

void        sched_set_algo(sched_algo_t algo);
void        sched_print_stats(void);

#endif /* _NOVOS_SCHEDULER_H_ */
