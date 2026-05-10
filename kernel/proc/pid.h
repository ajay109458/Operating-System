#ifndef _NOVOS_PID_H_
#define _NOVOS_PID_H_

#include "novos.h"

/* PID allocator: manages assignment and recycling of PIDs 1–PROC_MAX_PROCS-1.
 * PID 0 is reserved (idle/swapper); PID 1 is init. */

#define PID_MIN  1
#define PID_MAX  1023

void     pid_init(void);
uint32_t pid_alloc(void);
void     pid_free(uint32_t pid);
bool     pid_in_use(uint32_t pid);

#endif /* _NOVOS_PID_H_ */
