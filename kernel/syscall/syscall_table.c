#include "syscall/syscall.h"
#include "core/printk.h"
#include "core/panic.h"

/* Forward-declare every handler (defined in sys_*.c) */
int64_t sys_read(syscall_frame_t *f);
int64_t sys_write(syscall_frame_t *f);
int64_t sys_open(syscall_frame_t *f);
int64_t sys_close(syscall_frame_t *f);
int64_t sys_pipe(syscall_frame_t *f);
int64_t sys_dup(syscall_frame_t *f);
int64_t sys_dup2(syscall_frame_t *f);
int64_t sys_mmap(syscall_frame_t *f);
int64_t sys_munmap(syscall_frame_t *f);
int64_t sys_brk(syscall_frame_t *f);
int64_t sys_rt_sigaction(syscall_frame_t *f);
int64_t sys_rt_sigprocmask(syscall_frame_t *f);
int64_t sys_rt_sigreturn(syscall_frame_t *f);
int64_t sys_fork(syscall_frame_t *f);
int64_t sys_execve(syscall_frame_t *f);
int64_t sys_exit(syscall_frame_t *f);
int64_t sys_wait4(syscall_frame_t *f);
int64_t sys_kill(syscall_frame_t *f);
int64_t sys_getpid(syscall_frame_t *f);
int64_t sys_getppid(syscall_frame_t *f);

/* ── Syscall dispatch table ──────────────────────────────────────────────── *
 *
 * Indexed by syscall number (RAX on entry).  NULL entries return -ENOSYS.
 *
 * We use a sparse array matching Linux x86_64 numbers so that a
 * minimally-ported musl or diet-libc can work against NovOS syscalls.
 */
typedef int64_t (*syscall_fn_t)(syscall_frame_t *);

static const syscall_fn_t syscall_table[NSYSCALLS] = {
    [SYS_read]           = sys_read,
    [SYS_write]          = sys_write,
    [SYS_open]           = sys_open,
    [SYS_close]          = sys_close,
    [SYS_pipe]           = sys_pipe,
    [SYS_dup]            = sys_dup,
    [SYS_dup2]           = sys_dup2,
    [SYS_mmap]           = sys_mmap,
    [SYS_munmap]         = sys_munmap,
    [SYS_brk]            = sys_brk,
    [SYS_rt_sigaction]   = sys_rt_sigaction,
    [SYS_rt_sigprocmask] = sys_rt_sigprocmask,
    [SYS_rt_sigreturn]   = sys_rt_sigreturn,
    [SYS_fork]           = sys_fork,
    [SYS_execve]         = sys_execve,
    [SYS_exit]           = sys_exit,
    [SYS_wait4]          = sys_wait4,
    [SYS_kill]           = sys_kill,
    [SYS_getpid]         = sys_getpid,
    [SYS_getppid]        = sys_getppid,
};

int64_t syscall_dispatch(syscall_frame_t *frame) {
    uint64_t nr = frame->rax;

    if (nr >= NSYSCALLS || syscall_table[nr] == NULL) {
        printk(KERN_WARN "syscall: unknown number %lu from PID %u\n",
               nr, g_current_proc ? g_current_proc->pid : 0);
        return -38;   /* -ENOSYS */
    }

    int64_t ret = syscall_table[nr](frame);

    /* Write the return value back through the frame so the assembly stub
     * can pop it into RAX before SYSRET. */
    frame->rax = (uint64_t)ret;
    return ret;
}
