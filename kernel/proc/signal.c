#include "proc/signal.h"
#include "proc/exit.h"
#include "sched/scheduler.h"
#include "core/printk.h"

/* Default action table indexed by signal number */
static const sig_default_action_t sig_defaults[NSIG] = {
    [0]       = SIG_ACTION_IGN,
    [SIGHUP]  = SIG_ACTION_TERM,
    [SIGINT]  = SIG_ACTION_TERM,
    [SIGQUIT] = SIG_ACTION_CORE,
    [SIGILL]  = SIG_ACTION_CORE,
    [SIGTRAP] = SIG_ACTION_CORE,
    [SIGABRT] = SIG_ACTION_CORE,
    [SIGBUS]  = SIG_ACTION_CORE,
    [SIGFPE]  = SIG_ACTION_CORE,
    [SIGKILL] = SIG_ACTION_TERM,   /* cannot be caught */
    [SIGUSR1] = SIG_ACTION_TERM,
    [SIGSEGV] = SIG_ACTION_CORE,
    [SIGUSR2] = SIG_ACTION_TERM,
    [SIGPIPE] = SIG_ACTION_TERM,
    [SIGALRM] = SIG_ACTION_TERM,
    [SIGTERM] = SIG_ACTION_TERM,
    [SIGCHLD] = SIG_ACTION_IGN,
    [SIGCONT] = SIG_ACTION_CONT,
    [SIGSTOP] = SIG_ACTION_STOP,
    [SIGTSTP] = SIG_ACTION_STOP,
};

int proc_signal_send(process_t *target, int signo) {
    if (!target || signo <= 0 || signo >= NSIG) return -22;   /* -EINVAL */

    /* SIGKILL and SIGSTOP cannot be blocked or ignored */
    if (signo == SIGKILL || signo == SIGSTOP) {
        target->sig_pending |= (1U << signo);
        if (target->thread) thread_unblock(target->thread);
        return 0;
    }

    /* If the signal is blocked, still mark it pending (delivered when unblocked) */
    target->sig_pending |= (1U << signo);

    /* Wake the target if it's sleeping/blocked */
    if (target->thread &&
        (target->thread->state == THREAD_BLOCKED ||
         target->thread->state == THREAD_SLEEPING)) {
        thread_unblock(target->thread);
    }

    return 0;
}

void proc_signal_deliver(void) {
    process_t *proc = g_current_proc;
    if (!proc || !proc->sig_pending) return;

    uint32_t deliverable = proc->sig_pending & ~proc->sig_blocked;
    if (!deliverable) return;

    /* Process one signal per return-from-kernel */
    for (int sig = 1; sig < NSIG; sig++) {
        if (!(deliverable & (1U << sig))) continue;

        proc->sig_pending &= ~(1U << sig);
        sigaction_t *act = &proc->sigactions[sig];

        if (act->sa_handler == (sig_handler_t)SIG_IGN) continue;

        if (act->sa_handler != NULL && act->sa_handler != (sig_handler_t)SIG_DFL) {
            /* User-defined handler — Phase 8 wires this to user-space delivery */
            printk(KERN_DEBUG "signal: PID %u delivering SIG%d to user handler\n",
                   proc->pid, sig);
            /* TODO: set up user-space signal frame (Phase 8) */
            return;
        }

        /* Default action */
        sig_default_action_t def = (sig < NSIG) ? sig_defaults[sig] : SIG_ACTION_TERM;
        switch (def) {
            case SIG_ACTION_TERM:
            case SIG_ACTION_CORE:
                printk(KERN_INFO "signal: PID %u killed by SIG%d\n", proc->pid, sig);
                proc_exit(128 + sig);
                break;
            case SIG_ACTION_STOP:
                proc->state = PROC_STOPPED;
                thread_block();
                break;
            case SIG_ACTION_CONT:
                proc->state = PROC_RUNNING;
                break;
            case SIG_ACTION_IGN:
                break;
        }
        return;   /* one signal per delivery call */
    }
}

int proc_sigaction(int signo, const sigaction_t *act, sigaction_t *oldact) {
    process_t *proc = g_current_proc;
    if (!proc || signo <= 0 || signo >= NSIG) return -22;

    /* SIGKILL and SIGSTOP cannot be caught or ignored */
    if (signo == SIGKILL || signo == SIGSTOP) return -22;

    if (oldact) *oldact = proc->sigactions[signo];
    if (act)    proc->sigactions[signo] = *act;
    return 0;
}

int proc_sigprocmask(int how, const uint32_t *set, uint32_t *oldset) {
    process_t *proc = g_current_proc;
    if (!proc) return -22;

    if (oldset) *oldset = proc->sig_blocked;
    if (!set)   return 0;

    /* Never allow blocking SIGKILL or SIGSTOP */
    uint32_t mask = *set & ~((1U << SIGKILL) | (1U << SIGSTOP));

    switch (how) {
        case SIG_BLOCK:   proc->sig_blocked |=  mask; break;
        case SIG_UNBLOCK: proc->sig_blocked &= ~mask; break;
        case SIG_SETMASK: proc->sig_blocked  =  mask; break;
        default: return -22;
    }
    return 0;
}

int proc_kill(int32_t pid, int signo) {
    if (pid <= 0) return -22;   /* process groups not yet supported */
    process_t *target = proc_find((uint32_t)pid);
    if (!target) return -3;     /* -ESRCH */
    return proc_signal_send(target, signo);
}
