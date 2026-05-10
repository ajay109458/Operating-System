#include "proc/exit.h"
#include "proc/process.h"
#include "proc/signal.h"
#include "sched/scheduler.h"
#include "core/printk.h"

/* init (PID 1) adopts orphaned children when their parent exits */
static void reparent_children(process_t *proc) {
    process_t *child = proc->first_child;
    while (child) {
        process_t *next = child->next_sibling;
        child->parent      = g_init_proc;
        child->ppid        = g_init_proc ? g_init_proc->pid : 1;
        if (g_init_proc) {
            child->next_sibling     = g_init_proc->first_child;
            g_init_proc->first_child = child;
        }
        /* If a zombie child is now owned by init, wake init to reap it */
        if (child->state == PROC_ZOMBIE && g_init_proc && g_init_proc->thread) {
            thread_unblock(g_init_proc->thread);
        }
        child = next;
    }
    proc->first_child = NULL;
}

NORETURN void proc_exit(int code) {
    process_t *proc = g_current_proc;
    ASSERT(proc != NULL);

    printk(KERN_DEBUG "proc: PID %u '%s' exiting with code %d\n",
           proc->pid, proc->name, code);

    proc->exit_code = code;
    proc->state     = PROC_ZOMBIE;

    /* Reparent any children to init */
    reparent_children(proc);

    /* Wake the parent if it's sleeping in waitpid() */
    if (proc->parent && proc->parent->thread) {
        thread_unblock(proc->parent->thread);
    }

    /* Send SIGCHLD to parent */
    if (proc->parent) {
        proc_signal_send(proc->parent, SIGCHLD);
    }

    /* Yield — scheduler will not pick us again (state = ZOMBIE) */
    g_current_proc = NULL;
    if (proc->thread) {
        proc->thread->state = THREAD_ZOMBIE;
    }
    schedule();

    /* Unreachable */
    for (;;) __asm__ volatile ("hlt");
}

int32_t proc_waitpid(int32_t pid, int *wstatus, int options) {
    process_t *parent = g_current_proc;
    if (!parent) return -1;

    for (;;) {
        /* Search for a matching zombie child */
        process_t *child = parent->first_child;
        process_t *found = NULL;

        while (child) {
            bool match = (pid == -1) || ((uint32_t)pid == child->pid);
            if (match && child->state == PROC_ZOMBIE) {
                found = child;
                break;
            }
            child = child->next_sibling;
        }

        if (found) {
            /* Reap the zombie */
            int32_t cpid = (int32_t)found->pid;
            if (wstatus) {
                *wstatus = W_EXITCODE(found->exit_code);
            }
            /* Remove from parent's child list */
            process_t **pp = &parent->first_child;
            while (*pp && *pp != found) pp = &(*pp)->next_sibling;
            if (*pp) *pp = found->next_sibling;

            found->state = PROC_DEAD;
            proc_destroy(found);
            return cpid;
        }

        /* No zombie child found */
        bool has_children = (parent->first_child != NULL);
        if (!has_children) return -10;   /* -ECHILD */

        if (options & WNOHANG) return 0;

        /* Block until a child changes state */
        thread_block();
    }
}
