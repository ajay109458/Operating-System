#ifndef _NOVOS_PROCESS_H_
#define _NOVOS_PROCESS_H_

#include "novos.h"
#include "sched/scheduler.h"
#include "mm/vmm.h"

/* Maximum open file descriptors per process */
#define PROC_MAX_FDS      256
/* Maximum number of concurrent processes */
#define PROC_MAX_PROCS    1024
/* Maximum signal number */
#define NSIG              32

/* Forward declarations */
struct file;
struct vfs_inode;
struct signal_info;

/* Process states */
typedef enum {
    PROC_RUNNING  = 0,
    PROC_SLEEPING = 1,
    PROC_STOPPED  = 2,
    PROC_ZOMBIE   = 3,     /* exited, waiting for parent wait() */
    PROC_DEAD     = 4,     /* fully reaped */
} proc_state_t;

/* Signal disposition */
typedef enum {
    SIG_DFL = 0,           /* default action */
    SIG_IGN = 1,           /* ignore */
    SIG_HANDLER = 2,       /* user-defined handler */
} sig_disposition_t;

typedef void (*sig_handler_t)(int signo);

typedef struct sigaction {
    sig_handler_t    sa_handler;
    uint32_t         sa_mask;      /* signals blocked during handler */
    int              sa_flags;
} sigaction_t;

/* Open file table entry */
typedef struct {
    struct file *file;
    int          flags;
} fd_entry_t;

/* Process Control Block (PCB) — "task_struct" equivalent */
typedef struct process {
    /* Identity */
    uint32_t         pid;
    uint32_t         ppid;         /* parent PID */
    uint32_t         uid, gid;

    char             name[64];
    proc_state_t     state;

    /* Execution context (one main thread per process for now) */
    thread_t        *thread;       /* points into scheduler thread pool */

    /* Address space */
    paddr_t          pml4_phys;    /* CR3 value for this process */

    /* Parent/child relationships */
    struct process  *parent;
    struct process  *first_child;
    struct process  *next_sibling;

    /* Exit information */
    int              exit_code;
    bool             waited;       /* parent has called wait() */

    /* File descriptors */
    fd_entry_t       fds[PROC_MAX_FDS];
    int              cwd_fd;       /* current working directory FD */

    /* Signal handling */
    sigaction_t      sigactions[NSIG];
    uint32_t         sig_pending;  /* bitmask of pending signals */
    uint32_t         sig_blocked;  /* bitmask of blocked signals */

    /* Memory regions (VMAs — simplified) */
    vaddr_t          brk;          /* current heap break */
    vaddr_t          brk_start;    /* initial heap start */

    /* Statistics */
    uint64_t         ticks_user;
    uint64_t         ticks_kernel;
    uint64_t         start_tick;

} process_t;

/* ── Global process table ────────────────────────────────────────────────── */

extern process_t *g_process_table[PROC_MAX_PROCS];
extern process_t *g_current_proc;      /* currently running process */
extern process_t *g_init_proc;         /* PID 1 */

/* ── API ─────────────────────────────────────────────────────────────────── */

void       proc_init(void);
process_t *proc_create(const char *name, process_t *parent);
void       proc_destroy(process_t *proc);
process_t *proc_find(uint32_t pid);
void       proc_print_table(void);

/* FD management */
int        proc_alloc_fd(process_t *proc, struct file *file, int flags);
void       proc_free_fd(process_t *proc, int fd);
struct file *proc_get_file(process_t *proc, int fd);

/* Wire up stdin/stdout/stderr on a newly created process.
 * Defined in syscall/sys_io.c; call after proc_init() + syscall_init(). */
void proc_setup_stdio(process_t *proc);

#endif /* _NOVOS_PROCESS_H_ */
