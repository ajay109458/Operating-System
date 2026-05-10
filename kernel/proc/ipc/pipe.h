#ifndef _NOVOS_PIPE_H_
#define _NOVOS_PIPE_H_

#include "novos.h"
#include "proc/ipc/waitqueue.h"

/* Anonymous pipe — the simplest IPC primitive.
 *
 * Two file descriptors share one pipe_t:
 *   write_fd → pipe_write  →  ring buffer  → pipe_read  ← read_fd
 *
 * When the ring buffer is full, writers block until readers consume.
 * When the ring buffer is empty, readers block until writers produce.
 * When the write end is closed and the buffer is empty, readers see EOF (0).
 * When the read end is closed, writers receive -EPIPE.
 *
 * PIPE_BUF_SIZE is the POSIX-required atomic write boundary: a write of
 * at most PIPE_BUF_SIZE bytes is guaranteed not to be interleaved with
 * concurrent writes to the same pipe.
 */
#define PIPE_BUF_SIZE  4096

typedef struct {
    uint8_t      buf[PIPE_BUF_SIZE];   /* ring buffer storage */
    size_t       read_pos;             /* next byte to consume */
    size_t       write_pos;            /* next byte to produce */
    size_t       len;                  /* bytes available (invariant: 0..PIPE_BUF_SIZE) */

    int          refcount;             /* shared by parent+child across fork() */
    bool         read_closed;          /* no more readers */
    bool         write_closed;         /* no more writers */

    wait_queue_t read_wait;            /* threads blocked waiting for data */
    wait_queue_t write_wait;           /* threads blocked waiting for space */
} pipe_t;

/* Allocate and initialize a new pipe (both ends open, buffer empty). */
pipe_t *pipe_create(void);

/* Increment reference count (call in fork for inherited FDs). */
void    pipe_ref(pipe_t *p);

/* Decrement reference count; free when it reaches zero.
 * Wakes any remaining blocked threads with an error condition. */
void    pipe_unref(pipe_t *p);

/* Read up to 'n' bytes from the pipe into 'buf'.
 *   - Blocks if the buffer is empty and the write end is still open.
 *   - Returns 0 on EOF (buffer empty and write end closed).
 *   - Returns -EINVAL on bad arguments.
 */
ssize_t pipe_read(pipe_t *p, void *buf, size_t n);

/* Write exactly 'n' bytes from 'buf' into the pipe.
 *   - Blocks when the buffer is full until space becomes available.
 *   - Returns -EPIPE if the read end has been closed (no readers).
 *   - Returns -EINVAL on bad arguments.
 */
ssize_t pipe_write(pipe_t *p, const void *buf, size_t n);

/* Close the read end.  Wakes blocked writers with -EPIPE. */
void    pipe_close_read(pipe_t *p);

/* Close the write end.  Wakes blocked readers with EOF. */
void    pipe_close_write(pipe_t *p);

#endif /* _NOVOS_PIPE_H_ */
