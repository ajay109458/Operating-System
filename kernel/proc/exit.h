#ifndef _NOVOS_EXIT_H_
#define _NOVOS_EXIT_H_

#include "novos.h"
#include "proc/process.h"

/* exit_group: terminate the calling process with the given exit code.
 * Reparents children to init, wakes waiting parent, marks self as zombie.
 * Does not return. */
void NORETURN proc_exit(int code);

/* waitpid: wait for a child process to change state.
 *   pid  — child PID to wait for (-1 = any child)
 *   wstatus — pointer to store exit status (may be NULL)
 *   options — WNOHANG (0x1), WUNTRACED (0x2)
 * Returns PID of reaped child, 0 if WNOHANG and no child ready, -errno on error. */
int32_t proc_waitpid(int32_t pid, int *wstatus, int options);

/* WEXITSTATUS: extract exit code from wstatus */
#define WEXITSTATUS(s)  (((s) >> 8) & 0xFF)
#define WIFEXITED(s)    (((s) & 0xFF) == 0)
#define W_EXITCODE(ret) ((ret) << 8)

/* waitpid options */
#define WNOHANG    0x1
#define WUNTRACED  0x2

#endif /* _NOVOS_EXIT_H_ */
