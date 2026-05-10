#ifndef _NOVOS_SIGNAL_H_
#define _NOVOS_SIGNAL_H_

#include "novos.h"
#include "proc/process.h"

/* POSIX signal numbers (Linux-compatible subset) */
#define SIGHUP    1    /* Hangup */
#define SIGINT    2    /* Interrupt (Ctrl+C) */
#define SIGQUIT   3    /* Quit (Ctrl+\) */
#define SIGILL    4    /* Illegal instruction */
#define SIGTRAP   5    /* Trace/breakpoint trap */
#define SIGABRT   6    /* Abort */
#define SIGBUS    7    /* Bus error */
#define SIGFPE    8    /* Floating-point exception */
#define SIGKILL   9    /* Kill (cannot be caught or ignored) */
#define SIGUSR1   10   /* User-defined signal 1 */
#define SIGSEGV   11   /* Segmentation fault */
#define SIGUSR2   12   /* User-defined signal 2 */
#define SIGPIPE   13   /* Broken pipe */
#define SIGALRM   14   /* Alarm clock */
#define SIGTERM   15   /* Termination */
#define SIGCHLD   17   /* Child stopped or exited */
#define SIGCONT   18   /* Continue */
#define SIGSTOP   19   /* Stop (cannot be caught or ignored) */
#define SIGTSTP   20   /* Stop from terminal (Ctrl+Z) */

/* Default actions for signals */
typedef enum {
    SIG_ACTION_TERM,     /* terminate the process */
    SIG_ACTION_CORE,     /* terminate + core dump */
    SIG_ACTION_STOP,     /* stop the process */
    SIG_ACTION_CONT,     /* continue the process */
    SIG_ACTION_IGN,      /* ignore */
} sig_default_action_t;

/* Send a signal to a process */
int  proc_signal_send(process_t *target, int signo);

/* Deliver all pending signals for the current process.
 * Called on return from kernel (syscall exit, interrupt return to user). */
void proc_signal_deliver(void);

/* sigaction: install a signal handler */
int  proc_sigaction(int signo, const sigaction_t *act, sigaction_t *oldact);

/* sigprocmask: change the signal mask */
int  proc_sigprocmask(int how, const uint32_t *set, uint32_t *oldset);
#define SIG_BLOCK    0
#define SIG_UNBLOCK  1
#define SIG_SETMASK  2

/* kill: send signal to PID (or process group) */
int  proc_kill(int32_t pid, int signo);

#endif /* _NOVOS_SIGNAL_H_ */
