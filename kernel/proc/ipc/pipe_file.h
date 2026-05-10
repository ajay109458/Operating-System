#ifndef _NOVOS_PIPE_FILE_H_
#define _NOVOS_PIPE_FILE_H_

#include "fs/vfs.h"
#include "proc/ipc/pipe.h"

/* Wrap a pipe_t in two file_t objects for use in the FD table.
 * Each call to pipe_file_alloc_* increments the pipe's refcount.
 * When the file_t is closed (file_unref reaches 0), the close op
 * calls pipe_close_read or pipe_close_write and drops the refcount. */

file_t *pipe_file_alloc_read(pipe_t *p);
file_t *pipe_file_alloc_write(pipe_t *p);

#endif /* _NOVOS_PIPE_FILE_H_ */
