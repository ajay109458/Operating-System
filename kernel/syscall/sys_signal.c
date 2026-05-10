#include "syscall/syscall.h"
#include "proc/process.h"
#include "proc/signal.h"
#include "core/string.h"

/* ── rt_sigaction (SYS_rt_sigaction = 13) ────────────────────────────────── *
 *   int sigaction(int signum,
 *                 const struct sigaction *act,
 *                 struct sigaction *oldact,
 *                 size_t sigsetsize)
 *   RDI=signum, RSI=act (user ptr), RDX=oldact (user ptr), R10=sigsetsize
 */
int64_t sys_rt_sigaction(syscall_frame_t *f) {
    int   signo  = (int)(int64_t)f->rdi;
    const sigaction_t __user *uact    = (const sigaction_t __user *)f->rsi;
    sigaction_t __user       *uoldact = (sigaction_t __user *)f->rdx;

    sigaction_t kact    = {0};
    sigaction_t koldact = {0};

    if (uact && !access_ok(uact, sizeof(sigaction_t)))    return -14;
    if (uoldact && !access_ok(uoldact, sizeof(sigaction_t))) return -14;

    if (uact && copy_from_user(&kact, uact, sizeof(sigaction_t)) != 0)
        return -14;

    int ret = proc_sigaction(signo,
                             uact    ? &kact    : NULL,
                             uoldact ? &koldact : NULL);
    if (ret != 0) return ret;

    if (uoldact && copy_to_user(uoldact, &koldact, sizeof(sigaction_t)) != 0)
        return -14;

    return 0;
}

/* ── rt_sigprocmask (SYS_rt_sigprocmask = 14) ───────────────────────────── *
 *   int sigprocmask(int how, const sigset_t *set, sigset_t *oldset, size_t sz)
 *   RDI=how, RSI=set (user ptr), RDX=oldset (user ptr), R10=sigsetsize
 *
 *   NovOS uses a uint32_t bitmask (32 signals); we accept the Linux sigset_t
 *   (8 bytes on x86_64) and just use the low 32 bits.
 */
int64_t sys_rt_sigprocmask(syscall_frame_t *f) {
    int    how     = (int)(int64_t)f->rdi;
    const uint64_t __user *uset    = (const uint64_t __user *)f->rsi;
    uint64_t __user       *uoldset = (uint64_t __user *)f->rdx;

    uint32_t kset = 0, koldset = 0;

    if (uset) {
        if (!access_ok(uset, sizeof(uint64_t))) return -14;
        uint64_t tmp = 0;
        if (copy_from_user(&tmp, uset, sizeof(uint64_t)) != 0) return -14;
        kset = (uint32_t)tmp;
    }

    int ret = proc_sigprocmask(how, uset ? &kset : NULL, &koldset);
    if (ret != 0) return ret;

    if (uoldset) {
        if (!access_ok(uoldset, sizeof(uint64_t))) return -14;
        uint64_t tmp = koldset;
        if (copy_to_user(uoldset, &tmp, sizeof(uint64_t)) != 0) return -14;
    }

    return 0;
}

/* ── rt_sigreturn (SYS_rt_sigreturn = 15) ───────────────────────────────── *
 *   Used by the signal trampoline to return from a user signal handler.
 *   Phase 8 stub: full user-space signal frame is implemented in Phase 9.
 */
int64_t sys_rt_sigreturn(syscall_frame_t *f) {
    (void)f;
    /* When we implement user-space signal delivery (Phase 9), the trampoline
     * on the user stack will call SYS_rt_sigreturn.  The kernel then restores
     * the pre-signal register state from the signal frame.
     *
     * For now, simply return 0 — signals with user handlers print a debug
     * message in proc_signal_deliver() and don't actually redirect execution. */
    return 0;
}
