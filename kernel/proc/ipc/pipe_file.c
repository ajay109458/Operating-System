#include "proc/ipc/pipe_file.h"
#include "proc/ipc/pipe.h"
#include "fs/vfs.h"
#include "mm/kheap.h"
#include "core/panic.h"

/* ── Pipe file ops ───────────────────────────────────────────────────────── *
 *
 * A pipe_t is wrapped in two file_t objects: one for the read end (O_RDONLY)
 * and one for the write end (O_WRONLY).  The pipe_t is refcounted separately
 * (pipe_ref / pipe_unref); the file_t's close op decrements that refcount
 * and closes the appropriate end.
 */

static void pipe_file_close(file_t *f) {
    pipe_t *p = (pipe_t *)f->private;
    if (!p) return;
    if (f->flags == O_WRONLY)
        pipe_close_write(p);
    else
        pipe_close_read(p);
    pipe_unref(p);
    f->private = NULL;
}

static ssize_t pipe_file_read(file_t *f, void *buf, size_t n) {
    return pipe_read((pipe_t *)f->private, buf, n);
}

static ssize_t pipe_file_write(file_t *f, const void *buf, size_t n) {
    return pipe_write((pipe_t *)f->private, buf, n);
}

static int64_t pipe_file_seek(file_t *f, int64_t off, int whence) {
    (void)f; (void)off; (void)whence;
    return -29;   /* -ESPIPE: illegal seek on a pipe */
}

static const file_ops_t pipe_read_ops = {
    .close  = pipe_file_close,
    .read   = pipe_file_read,
    .seek   = pipe_file_seek,
};

static const file_ops_t pipe_write_ops = {
    .close  = pipe_file_close,
    .write  = pipe_file_write,
    .seek   = pipe_file_seek,
};

/* ── Public constructors ─────────────────────────────────────────────────── */

file_t *pipe_file_alloc_read(pipe_t *p) {
    ASSERT(p != NULL);
    file_t *f = file_alloc();
    if (!f) return NULL;
    pipe_ref(p);
    f->private = p;
    f->flags   = O_RDONLY;
    f->ops     = &pipe_read_ops;
    return f;
}

file_t *pipe_file_alloc_write(pipe_t *p) {
    ASSERT(p != NULL);
    file_t *f = file_alloc();
    if (!f) return NULL;
    pipe_ref(p);
    f->private = p;
    f->flags   = O_WRONLY;
    f->ops     = &pipe_write_ops;
    return f;
}
