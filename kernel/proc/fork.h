#ifndef _NOVOS_FORK_H_
#define _NOVOS_FORK_H_

#include "proc/process.h"

/* fork: duplicate the current process.
 * Returns child PID to parent, 0 to child, -1 on error. */
int32_t proc_fork(void);

/* clone: create a thread (shares address space).
 * Used internally by pthreads — simplified version. */
int32_t proc_clone(void (*fn)(void *), void *arg, void *stack, size_t stack_size);

#endif /* _NOVOS_FORK_H_ */
