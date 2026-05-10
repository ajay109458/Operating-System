#include "proc/process.h"
#include "proc/pid.h"
#include "fs/vfs.h"
#include "mm/kheap.h"
#include "mm/vmm.h"
#include "core/panic.h"
#include "core/printk.h"
#include "core/string.h"
#include "arch/x86_64/pit.h"

process_t *g_process_table[PROC_MAX_PROCS];
process_t *g_current_proc = NULL;
process_t *g_init_proc    = NULL;

void proc_init(void) {
    memset(g_process_table, 0, sizeof(g_process_table));
    pid_init();
    printk(KERN_INFO "proc: process table initialized (%d slots)\n", PROC_MAX_PROCS);
}

process_t *proc_create(const char *name, process_t *parent) {
    process_t *proc = (process_t *)kzalloc(sizeof(process_t));
    if (!proc) kernel_panic("proc_create: out of memory");

    proc->pid        = pid_alloc();
    proc->ppid       = parent ? parent->pid : 0;
    proc->parent     = parent;
    proc->state      = PROC_RUNNING;
    proc->start_tick = g_pit_ticks;
    proc->uid        = parent ? parent->uid : 0;
    proc->gid        = parent ? parent->gid : 0;
    proc->cwd_fd     = -1;

    /* Default signal dispositions: all SIG_DFL */
    for (int i = 0; i < NSIG; i++) {
        proc->sigactions[i].sa_handler = NULL;
    }

    strncpy(proc->name, name ? name : "unnamed", sizeof(proc->name) - 1);

    /* Allocate a new address space for the process */
    proc->pml4_phys = vmm_new_address_space();

    /* Heap starts at a conventional user-space address */
    proc->brk_start = 0x0000000010000000UL;
    proc->brk       = proc->brk_start;

    /* Insert into process table */
    ASSERT(proc->pid < PROC_MAX_PROCS);
    g_process_table[proc->pid] = proc;

    /* Link into parent's child list */
    if (parent) {
        proc->next_sibling   = parent->first_child;
        parent->first_child  = proc;
    }

    printk(KERN_DEBUG "proc: created PID=%u '%s' (parent=%u)\n",
           proc->pid, proc->name, proc->ppid);
    return proc;
}

void proc_destroy(process_t *proc) {
    if (!proc) return;

    /* Close all open file descriptors */
    for (int i = 0; i < PROC_MAX_FDS; i++) {
        if (proc->fds[i].file) {
            proc_free_fd(proc, i);
        }
    }

    /* Remove from parent's child list */
    if (proc->parent) {
        process_t **pp = &proc->parent->first_child;
        while (*pp && *pp != proc) {
            pp = &(*pp)->next_sibling;
        }
        if (*pp) *pp = proc->next_sibling;
    }

    g_process_table[proc->pid] = NULL;
    pid_free(proc->pid);
    kfree(proc);
}

process_t *proc_find(uint32_t pid) {
    if (pid >= PROC_MAX_PROCS) return NULL;
    return g_process_table[pid];
}

void proc_print_table(void) {
    printk(KERN_INFO "%-6s  %-6s  %-8s  %-10s  %s\n",
           "PID", "PPID", "STATE", "TICKS", "NAME");
    printk("──────  ──────  ────────  ──────────  ────────────────\n");
    for (int i = 0; i < PROC_MAX_PROCS; i++) {
        process_t *p = g_process_table[i];
        if (!p) continue;
        static const char *states[] = {
            "RUNNING", "SLEEPING", "STOPPED", "ZOMBIE", "DEAD"
        };
        const char *state = (p->state <= PROC_DEAD) ? states[p->state] : "UNKNOWN";
        printk("%-6u  %-6u  %-8s  %-10u  %s\n",
               p->pid, p->ppid, state,
               (uint32_t)(p->ticks_user + p->ticks_kernel),
               p->name);
    }
}

/* ── File descriptor management ──────────────────────────────────────────── */

int proc_alloc_fd(process_t *proc, struct file *file, int flags) {
    for (int i = 0; i < PROC_MAX_FDS; i++) {
        if (!proc->fds[i].file) {
            proc->fds[i].file  = file;
            proc->fds[i].flags = flags;
            return i;
        }
    }
    return -1;   /* EMFILE: too many open files */
}

void proc_free_fd(process_t *proc, int fd) {
    if (fd < 0 || fd >= PROC_MAX_FDS) return;
    if (proc->fds[fd].file)
        file_unref((file_t *)proc->fds[fd].file);
    proc->fds[fd].file  = NULL;
    proc->fds[fd].flags = 0;
}

struct file *proc_get_file(process_t *proc, int fd) {
    if (fd < 0 || fd >= PROC_MAX_FDS) return NULL;
    return proc->fds[fd].file;
}
