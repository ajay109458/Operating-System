#ifndef _NOVOS_NOVFS_H_
#define _NOVOS_NOVFS_H_

#include "novos.h"
#include "fs/vfs.h"

/* ── NovFS on-disk format ─────────────────────────────────────────────────── *
 *
 * NovFS is NovOS's native simple filesystem.  All block numbers are 32-bit,
 * addressing 4 KB blocks for a maximum volume size of ~16 TB.
 *
 * Layout (block numbers):
 *   0               Superblock
 *   1               Inode bitmap  (1 bit per inode)
 *   2               Block bitmap  (1 bit per data block)
 *   3 … itable_end  Inode table   (NOVFS_INODE_SIZE bytes each)
 *   itable_end+1 …  Data blocks
 *
 * Inode table blocks = ceil(total_inodes × NOVFS_INODE_SIZE / block_size).
 * The root directory always has inode number 1.
 *
 * Directory entries are 64 bytes: 4-byte ino + 1-byte name_len + 59-byte name.
 * Each 4 KB block holds 64 entries.  Inode number 0 marks a deleted entry.
 */

#define NOVFS_MAGIC        0x4E6F7653U   /* "NovS" */
#define NOVFS_VERSION      1
#define NOVFS_BLOCK_SIZE   4096
#define NOVFS_INODE_SIZE   128           /* bytes per inode */
#define NOVFS_NAME_MAX     58            /* max filename length (excl. NUL) */
#define NOVFS_DIRECT_BLKS  10
#define NOVFS_ROOT_INO     1

/* Superblock — occupies the first 4096 bytes of the volume. */
typedef struct PACKED {
    uint32_t magic;
    uint32_t version;
    uint32_t block_size;
    uint32_t total_blocks;
    uint32_t total_inodes;
    uint32_t free_blocks;
    uint32_t free_inodes;
    uint32_t inode_bitmap_block;   /* always 1 */
    uint32_t block_bitmap_block;   /* always 2 */
    uint32_t inode_table_block;    /* always 3 */
    uint32_t data_block_start;     /* = 3 + ceil(total_inodes*128/4096) */
    uint32_t root_ino;             /* always NOVFS_ROOT_INO */
    uint8_t  _pad[4096 - 48];
} novfs_sb_t;

/* On-disk inode (128 bytes). */
typedef struct PACKED {
    uint32_t mode;                         /* S_IFDIR | S_IFREG | perms */
    uint32_t uid, gid;
    uint32_t nlink;
    uint64_t size;                         /* file size in bytes */
    uint64_t mtime;                        /* modification time */
    uint32_t blocks[NOVFS_DIRECT_BLKS];   /* direct data block numbers */
    uint32_t indirect;                     /* single-indirect block */
    uint32_t double_indirect;             /* double-indirect block */
    uint8_t  _pad[128 - 4 - 4 - 4 - 4 - 8 - 8
                  - NOVFS_DIRECT_BLKS*4 - 4 - 4];
} novfs_inode_t;

/* On-disk directory entry (64 bytes). */
typedef struct PACKED {
    uint32_t ino;
    uint8_t  name_len;
    char     name[NOVFS_NAME_MAX + 1];   /* 59 bytes: 58 + NUL */
} novfs_dirent_t;

#define NOVFS_DIRENTS_PER_BLOCK  (NOVFS_BLOCK_SIZE / sizeof(novfs_dirent_t))

/* ── Mount / driver API ──────────────────────────────────────────────────── */

/* Mount a NovFS volume.  'read_block' is called to read block 'blkno' into
 * the 4 KB buffer 'buf'.  Returns NULL on failure. */
typedef int (*novfs_read_block_fn)(void *ctx, uint32_t blkno, void *buf);
typedef int (*novfs_write_block_fn)(void *ctx, uint32_t blkno, const void *buf);

sb_t *novfs_mount(novfs_read_block_fn read_fn,
                  novfs_write_block_fn write_fn,
                  void *ctx);

#endif /* _NOVOS_NOVFS_H_ */
