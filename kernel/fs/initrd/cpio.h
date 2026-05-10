#ifndef _NOVOS_CPIO_H_
#define _NOVOS_CPIO_H_

#include "novos.h"

/* CPIO "newc" archive format (magic "070701").
 *
 * Layout of each record:
 *   1. 110-byte ASCII header (fields as 8-digit hex strings)
 *   2. Filename (header.namesize bytes, includes NUL; padded to 4-byte
 *      boundary measured from the start of the header)
 *   3. File data (header.filesize bytes; padded to 4-byte boundary
 *      measured from the start of the file data)
 *
 * The archive ends with a record whose filename is "TRAILER!!!".
 * Inode number 0 indicates an empty (deleted) entry.
 */

#define CPIO_NEWC_MAGIC  "070701"
#define CPIO_TRAILER     "TRAILER!!!"

/* On-disk header — all fields are ASCII hex, NO null terminator within fields */
typedef struct PACKED {
    char magic[6];       /* "070701" */
    char ino[8];         /* inode number */
    char mode[8];        /* file type + permissions */
    char uid[8];
    char gid[8];
    char nlink[8];
    char mtime[8];
    char filesize[8];    /* file data size in bytes */
    char devmajor[8];
    char devminor[8];
    char rdevmajor[8];
    char rdevminor[8];
    char namesize[8];    /* length of filename including NUL */
    char check[8];       /* always "00000000" */
} cpio_newc_hdr_t;      /* total: 110 bytes */

/* Parsed representation of one CPIO entry */
typedef struct {
    uint32_t    ino;
    uint32_t    mode;
    uint32_t    uid, gid;
    uint32_t    nlink;
    uint32_t    mtime;
    uint64_t    filesize;
    const char *name;       /* pointer into archive, NUL-terminated */
    const void *data;       /* pointer into archive (NULL for dirs) */
} cpio_entry_t;

/* Iterator state for walking a CPIO archive */
typedef struct {
    const uint8_t *base;    /* start of archive in memory */
    size_t         size;    /* total archive size in bytes */
    const uint8_t *cur;     /* current read position */
} cpio_iter_t;

/* Initialise the iterator for an archive at [base, base+size). */
void cpio_iter_init(cpio_iter_t *it, const void *base, size_t size);

/* Advance to the next entry.  Returns true and fills *entry on success.
 * Returns false at TRAILER!!! or on malformed data. */
bool cpio_iter_next(cpio_iter_t *it, cpio_entry_t *entry);

#endif /* _NOVOS_CPIO_H_ */
