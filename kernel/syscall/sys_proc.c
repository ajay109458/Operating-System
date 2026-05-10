#include "syscall/syscall.h"
#include "proc/process.h"
#include "proc/fork.h"
#include "proc/exec.h"
#include "proc/exit.h"
#include "proc/signal.h"
#include "core/printk.h"
#include "core/string.h"

/* ── getpid (SYS_getpid = 39) ───────────────────────────────────────────── */
int64_t sys_getpid(syscall_frame_t *f) {
    (void)f;
    return g_current_proc ? (int64_t)g_current_proc->pid : -22;
}

/* ── getppid (SYS_getppid = 110) ────────────────────────────────────────── */
int64_t sys_getppid(syscall_frame_t *f) {
    (void)f;
    return g_current_proc ? (int64_t)g_current_proc->ppid : -22;
}

/* ── fork (SYS_fork = 57) ────────────────────────────────────────────────── *
 *   pid_t fork(void)
 *   Returns child PID to parent, 0 to child, -errno on error.
 *
 *   The child inherits a copy of the parent's address space (CoW), file
 *   descriptors, signal dispositions, and register state.  The child's
 *   RAX is set to 0 by proc_fork() (it patches the child thread's context).
 */
int64_t sys_fork(syscall_frame_t *f) {
    (void)f;
    process_t *child = proc_fork();
    if (!child) return -12;   /* -ENOMEM */
    return (int64_t)child->pid;
}

/* ── execve (SYS_execve = 59) ────────────────────────────────────────────── *
 *   int execve(const char *pathname, char *const argv[], char *const envp[])
 *   RDI=pathname, RSI=argv, RDX=envp
 *
 *   Phase 9 will look up the path in the VFS.  Until then, returns -ENOSYS.
 */
int64_t sys_execve(syscall_frame_t *f) {
    const char __user *upath = (const char __user *)f->rdi;
    (void)f->rsi;   /* argv */
    (void)f->rdx;   /* envp */

    char path[256] = {0};
    if (!access_ok(upath, 1)) return -14;
    if (copy_from_user(path, upath, sizeof(path) - 1) != 0) return -14;

    return proc_execve(path, NULL, NULL);   /* -ENOSYS until Phase 9 */
}

/* ── exit (SYS_exit = 60) ────────────────────────────────────────────────── *
 *   void exit(int status)
 *   Does not return.
 */
int64_t sys_exit(syscall_frame_t *f) {
    int code = (int)(int64_t)f->rdi;
    proc_exit(code);
    /* NORETURN — but the compiler doesn't know that; return a dummy value
     * to satisfy the int64_t return type. */
    __builtin_unreachable();
}

/* ── wait4 (SYS_wait4 = 61) ──────────────────────────────────────────────── *
 *   pid_t wait4(pid_t pid, int *wstatus, int options, struct rusage *rusage)
 *   RDI=pid, RSI=wstatus (user ptr), RDX=options, R10=rusage (ignored)
 *   Returns PID of reaped child, 0 (WNOHANG), or -errno.
 */
int64_t sys_wait4(syscall_frame_t *f) {
    int32_t  pid     = (int32_t)(int64_t)f->rdi;
    int __user *uwst = (int __user *)f->rsi;
    int      options = (int)(int64_t)f->rdx;

    if (uwst && !access_ok(uwst, sizeof(int))) return -14;

    int wstatus = 0;
    int32_t ret = proc_waitpid(pid, &wstatus, options);
    if (ret > 0 && uwst) {
        if (copy_to_user(uwst, &wstatus, sizeof(wstatus)) != 0)
            return -14;
    }
    return (int64_t)ret;
}

/* ── kill (SYS_kill = 62) ────────────────────────────────────────────────── *
 *   int kill(pid_t pid, int sig)
 *   RDI=pid, RSI=sig
 */
int64_t sys_kill(syscall_frame_t *f) {
    int32_t pid = (int32_t)(int64_t)f->rdi;
    int     sig = (int)(int64_t)f->rsi;
    return (int64_t)proc_kill(pid, sig);
}
