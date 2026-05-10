#ifndef _NOVOS_INITRD_H_
#define _NOVOS_INITRD_H_

#include "novos.h"
#include "fs/vfs.h"

/* Mount a CPIO newc archive as a read-only in-memory filesystem.
 *
 * Parameters:
 *   data — pointer to the start of the CPIO archive in kernel-mapped memory
 *   size — total archive size in bytes
 *
 * Returns a superblock ready for vfs_mount("/", sb), or NULL on failure.
 * The returned superblock holds a complete in-memory directory tree built
 * by parsing the CPIO archive once.  The file data pointers point directly
 * into the archive, so the archive memory must remain valid for the lifetime
 * of the superblock.
 */
sb_t *initrd_mount(const void *data, size_t size);

#endif /* _NOVOS_INITRD_H_ */
