#include "syscall/syscall.h"
#include "proc/process.h"
#include "proc/ipc/pipe.h"
#include "proc/ipc/pipe_file.h"
#include "fs/vfs.h"
#include "core/printk.h"
#include "core/string.h"
#include "arch/x86_64/serial.h"

/* ── Console file ops (stdin/stdout/stderr) ──────────────────────────────── *
 *
 * Until a real TTY driver exists, stdout and stderr write to the serial port.
 * stdin reads are not yet implemented (returns 0 = EOF).
 */

static ssize_t console_write(file_t *f, const void *buf, size_t n) {
    (void)f;
    const char *src = (const char *)buf;
    for (size_t i = 0; i < n; i++) serial1_putchar(src[i]);
    return (ssize_t)n;
}

static ssize_t console_read(file_t *f, void *buf, size_t n) {
    (void)f; (void)buf; (void)n;
    return 0;   /* EOF — no keyboard input yet */
}

static const file_ops_t console_fops = {
    .read  = console_read,
    .write = console_write,
};

static file_t g_console_stdin  = { .ops = &console_fops, .flags = O_RDONLY, .refcount = 99 };
static file_t g_console_stdout = { .ops = &console_fops, .flags = O_WRONLY, .refcount = 99 };
static file_t g_console_stderr = { .ops = &console_fops, .flags = O_WRONLY, .refcount = 99 };

/* Install stdin/stdout/stderr for a new process (called from proc_init or fork). */
void proc_setup_stdio(process_t *proc) {
    proc->fds[0].file  = &g_console_stdin;
    proc->fds[0].flags = O_RDONLY;
    proc->fds[1].file  = &g_console_stdout;
    proc->fds[1].flags = O_WRONLY;
    proc->fds[2].file  = &g_console_stderr;
    proc->fds[2].flags = O_WRONLY;
}

/* ── read (SYS_read = 0) ─────────────────────────────────────────────────── */
int64_t sys_read(syscall_frame_t *f) {
    int    fd    = (int)f->rdi;
    void  *ubuf  = (void *)f->rsi;
    size_t count = (size_t)f->rdx;

    process_t *proc = g_current_proc;
    if (!proc || fd < 0 || fd >= PROC_MAX_FDS) return -9;
    if (!access_ok(ubuf, count))               return -14;

    file_t *file = proc_get_file(proc, fd);
    if (!file || !file->ops) return -9;

    /* Copy into kernel buffer then to user (safe path for all file types) */
    void *kbuf = (count <= 4096) ? __builtin_alloca(count) : NULL;
    if (!kbuf) return -12;   /* -ENOMEM — large reads not supported via alloca */

    ssize_t n = vfs_read(file, kbuf, count);
    if (n <= 0) return n;

    if (copy_to_user(ubuf, kbuf, (size_t)n) != 0) return -14;
    return n;
}

/* ── write (SYS_write = 1) ───────────────────────────────────────────────── */
int64_t sys_write(syscall_frame_t *f) {
    int         fd    = (int)f->rdi;
    const void *ubuf  = (const void *)f->rsi;
    size_t      count = (size_t)f->rdx;

    process_t *proc = g_current_proc;
    if (!proc || fd < 0 || fd >= PROC_MAX_FDS) return -9;
    if (!access_ok(ubuf, count))               return -14;

    file_t *file = proc_get_file(proc, fd);
    if (!file || !file->ops) return -9;

    /* Copy user data to kernel buffer */
    void *kbuf = (count <= 4096) ? __builtin_alloca(count) : NULL;
    if (!kbuf) return -12;
    if (copy_from_user(kbuf, ubuf, count) != 0) return -14;

    return vfs_write(file, kbuf, count);
}

/* ── open (SYS_open = 2) ─────────────────────────────────────────────────── */
int64_t sys_open(syscall_frame_t *f) {
    const char __user *upath = (const char __user *)f->rdi;
    int   flags = (int)(int64_t)f->rsi;
    uint32_t mode = (uint32_t)f->rdx;

    if (!access_ok(upath, 1)) return -14;

    char path[256] = {0};
    if (copy_from_user(path, upath, sizeof(path) - 1) != 0) return -14;

    process_t *proc = g_current_proc;
    if (!proc) return -22;

    int err = 0;
    file_t *file = vfs_open(path, flags, mode, &err);
    if (!file) return err ? err : -2;

    int fd = proc_alloc_fd(proc, file, flags);
    if (fd < 0) { file_unref(file); return -24; }
    return fd;
}

/* ── close (SYS_close = 3) ───────────────────────────────────────────────── */
int64_t sys_close(syscall_frame_t *f) {
    int fd = (int)f->rdi;
    process_t *proc = g_current_proc;
    if (!proc || fd < 0 || fd >= PROC_MAX_FDS) return -9;

    file_t *file = proc_get_file(proc, fd);
    if (!file) return -9;

    proc_free_fd(proc, fd);
    return 0;
}

/* ── pipe (SYS_pipe = 22) ────────────────────────────────────────────────── */
int64_t sys_pipe(syscall_frame_t *f) {
    int __user *upipefd = (int __user *)f->rdi;
    if (!access_ok(upipefd, 2 * sizeof(int))) return -14;

    process_t *proc = g_current_proc;
    if (!proc) return -22;

    pipe_t *p = pipe_create();
    if (!p) return -12;

    file_t *read_file  = pipe_file_alloc_read(p);
    file_t *write_file = pipe_file_alloc_write(p);
    pipe_unref(p);   /* pipe_file_alloc_* each took a ref; drop our initial ref */

    if (!read_file || !write_file) {
        if (read_file)  file_unref(read_file);
        if (write_file) file_unref(write_file);
        return -12;
    }

    int rfd = proc_alloc_fd(proc, read_file,  O_RDONLY);
    int wfd = proc_alloc_fd(proc, write_file, O_WRONLY);

    if (rfd < 0 || wfd < 0) {
        if (rfd >= 0) proc_free_fd(proc, rfd);
        file_unref(read_file);
        file_unref(write_file);
        return -24;
    }

    int kbuf[2] = { rfd, wfd };
    if (copy_to_user(upipefd, kbuf, sizeof(kbuf)) != 0) {
        proc_free_fd(proc, rfd);
        proc_free_fd(proc, wfd);
        return -14;
    }
    return 0;
}

/* ── dup (SYS_dup = 32) ──────────────────────────────────────────────────── */
int64_t sys_dup(syscall_frame_t *f) {
    int oldfd = (int)f->rdi;
    process_t *proc = g_current_proc;
    if (!proc || oldfd < 0 || oldfd >= PROC_MAX_FDS) return -9;

    file_t *file = proc_get_file(proc, oldfd);
    if (!file) return -9;

    file_ref(file);
    int newfd = proc_alloc_fd(proc, file, proc->fds[oldfd].flags);
    if (newfd < 0) { file_unref(file); return -24; }
    return newfd;
}

/* ── dup2 (SYS_dup2 = 33) ────────────────────────────────────────────────── */
int64_t sys_dup2(syscall_frame_t *f) {
    int oldfd = (int)f->rdi;
    int newfd = (int)f->rsi;
    process_t *proc = g_current_proc;
    if (!proc) return -22;
    if (oldfd < 0 || oldfd >= PROC_MAX_FDS) return -9;
    if (newfd < 0 || newfd >= PROC_MAX_FDS) return -9;

    file_t *file = proc_get_file(proc, oldfd);
    if (!file) return -9;
    if (newfd == oldfd) return newfd;

    /* Close newfd if open */
    file_t *old = proc_get_file(proc, newfd);
    if (old) {
        proc_free_fd(proc, newfd);
    }

    file_ref(file);
    proc->fds[newfd].file  = file;
    proc->fds[newfd].flags = proc->fds[oldfd].flags;
    return newfd;
}
