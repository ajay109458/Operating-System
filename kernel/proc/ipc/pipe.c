#include "proc/ipc/pipe.h"
#include "mm/kheap.h"
#include "core/panic.h"
#include "core/string.h"

pipe_t *pipe_create(void) {
    pipe_t *p = kzalloc(sizeof(pipe_t));
    if (!p) return NULL;
    p->refcount = 1;
    wq_init(&p->read_wait);
    wq_init(&p->write_wait);
    return p;
}

void pipe_ref(pipe_t *p) {
    if (!p) return;
    uint64_t rflags = irq_save();
    p->refcount++;
    irq_restore(rflags);
}

void pipe_unref(pipe_t *p) {
    if (!p) return;
    uint64_t rflags = irq_save();
    int refs = --p->refcount;
    if (refs <= 0) {
        /* Final reference dropped — force EOF/EPIPE for any late waiters. */
        p->read_closed = p->write_closed = true;
        wq_wake_all(&p->read_wait);
        wq_wake_all(&p->write_wait);
        irq_restore(rflags);
        kfree(p);
        return;
    }
    irq_restore(rflags);
}

/* ── Ring-buffer helpers (call with IRQs disabled) ───────────────────────── */

static size_t ring_read(pipe_t *p, uint8_t *dst, size_t n) {
    size_t count = (n < p->len) ? n : p->len;
    for (size_t i = 0; i < count; i++) {
        dst[i]    = p->buf[p->read_pos];
        p->read_pos = (p->read_pos + 1) % PIPE_BUF_SIZE;
    }
    p->len -= count;
    return count;
}

static size_t ring_write(pipe_t *p, const uint8_t *src, size_t n) {
    size_t space = PIPE_BUF_SIZE - p->len;
    size_t count = (n < space) ? n : space;
    for (size_t i = 0; i < count; i++) {
        p->buf[p->write_pos] = src[i];
        p->write_pos = (p->write_pos + 1) % PIPE_BUF_SIZE;
    }
    p->len += count;
    return count;
}

/* ── Public API ──────────────────────────────────────────────────────────── */

ssize_t pipe_read(pipe_t *p, void *buf, size_t n) {
    if (!p || !buf || p->read_closed) return -22;   /* -EINVAL */
    if (n == 0) return 0;

    uint8_t *dst = (uint8_t *)buf;

    uint64_t rflags = irq_save();

    /* Block until at least one byte is available or write end is closed. */
    while (p->len == 0) {
        if (p->write_closed) {
            irq_restore(rflags);
            return 0;   /* EOF */
        }
        wait_node_t node;
        wq_wait(&p->read_wait, &node, &rflags);
        /* rflags is now re-saved (IRQs disabled) — loop to re-check */
    }

    /* Data available — read as much as the caller asked for. */
    size_t got = ring_read(p, dst, n);

    /* Notify any blocked writers that space has opened up. */
    wq_wake_one(&p->write_wait);

    irq_restore(rflags);
    return (ssize_t)got;
}

ssize_t pipe_write(pipe_t *p, const void *buf, size_t n) {
    if (!p || !buf || p->write_closed) return -22;   /* -EINVAL */
    if (n == 0) return 0;

    const uint8_t *src   = (const uint8_t *)buf;
    size_t         total = 0;

    uint64_t rflags = irq_save();

    while (total < n) {
        if (p->read_closed) {
            irq_restore(rflags);
            return -32;   /* -EPIPE: broken pipe, no readers */
        }

        size_t space = PIPE_BUF_SIZE - p->len;
        if (space == 0) {
            /* Buffer full — block until a reader frees space. */
            wait_node_t node;
            wq_wait(&p->write_wait, &node, &rflags);
            continue;   /* re-check space after wakeup */
        }

        size_t written = ring_write(p, src + total, n - total);
        total += written;

        /* Notify a blocked reader that data is available. */
        wq_wake_one(&p->read_wait);
    }

    irq_restore(rflags);
    return (ssize_t)total;
}

void pipe_close_read(pipe_t *p) {
    if (!p) return;
    uint64_t rflags = irq_save();
    p->read_closed = true;
    /* Unblock all writers so they see -EPIPE. */
    wq_wake_all(&p->write_wait);
    irq_restore(rflags);
}

void pipe_close_write(pipe_t *p) {
    if (!p) return;
    uint64_t rflags = irq_save();
    p->write_closed = true;
    /* Unblock all readers so they see EOF. */
    wq_wake_all(&p->read_wait);
    irq_restore(rflags);
}
