#ifndef _NOVOS_PROCFS_H_
#define _NOVOS_PROCFS_H_

#include "novos.h"
#include "fs/vfs.h"

/* Mount the procfs virtual filesystem.
 * Call vfs_mount("/proc", procfs_mount()) after vfs_init().
 *
 * Directory tree:
 *   /proc/                  — list of PIDs + special files
 *   /proc/<pid>/            — per-process directory
 *   /proc/<pid>/status      — human-readable process status
 *   /proc/<pid>/maps        — memory regions (stub)
 *   /proc/meminfo           — physical memory statistics
 *   /proc/scheduler         — MLFQ queue stats
 */
sb_t *procfs_mount(void);

#endif /* _NOVOS_PROCFS_H_ */
