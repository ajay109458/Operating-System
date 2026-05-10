#ifndef _NOVOS_EXEC_H_
#define _NOVOS_EXEC_H_

#include "novos.h"

/* execve: replace the current process image with a new ELF binary.
 * path  — path to the ELF executable (from filesystem)
 * argv  — NUL-terminated argument vector (argv[0] = program name)
 * envp  — NUL-terminated environment vector
 *
 * On success, does not return (the calling process's image is replaced).
 * On failure, returns -errno. */
int proc_execve(const char *path, const char **argv, const char **envp);

/* Load an ELF binary from a buffer (used for initrd-embedded programs) */
int proc_exec_elf(const void *elf_data, size_t elf_size,
                  const char **argv, const char **envp);

#endif /* _NOVOS_EXEC_H_ */
