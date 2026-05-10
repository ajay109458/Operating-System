/*
 * mknovfs — NovFS disk image formatter and population tool
 *
 * Usage:
 *   mknovfs <source-dir> <output-image> [size-in-mb]
 *
 * Creates a NovFS-formatted raw disk image and populates it with the
 * contents of <source-dir>.  Default image size is 16 MB.
 *
 * NovFS on-disk layout:
 *   Block 0          Superblock (4096 bytes)
 *   Block 1          Inode bitmap (1 bit per inode)
 *   Block 2          Data block bitmap (1 bit per data block)
 *   Blocks 3..N      Inode table (128 bytes per inode, tightly packed)
 *   Blocks N+1..     Data blocks (4096 bytes each)
 *
 * Root directory is always inode 1.
 */

#define _POSIX_C_SOURCE  200809L

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <dirent.h>
#include <fcntl.h>
#include <time.h>
#include <assert.h>

#ifdef _WIN32
#  include <io.h>
#  include <direct.h>
#  define S_ISREG(m) (((m) & _S_IFMT) == _S_IFREG)
#  define S_ISDIR(m) (((m) & _S_IFMT) == _S_IFDIR)
#endif

/* ── NovFS constants (must match kernel/fs/novfs/novfs.h) ─────────────────── */

#define NOVFS_MAGIC           0x4E6F7653U
#define NOVFS_VERSION         1
#define NOVFS_BLOCK_SIZE      4096
#define NOVFS_INODE_SIZE      128
#define NOVFS_NAME_MAX        58
#define NOVFS_DIRECT_BLKS     10
#define NOVFS_ROOT_INO        1
#define NOVFS_DIRENTS_PER_BLK (NOVFS_BLOCK_SIZE / 64)  /* 64 */

/* Mode bits */
#define S_IFREG_NV  0x8000
#define S_IFDIR_NV  0x4000
#define S_IRWXU_NV  0700
#define S_IRWXG_NV  0070
#define S_IRWXO_NV  0007

/* ── On-disk structs ──────────────────────────────────────────────────────── */

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t version;
    uint32_t block_size;
    uint32_t total_blocks;
    uint32_t total_inodes;
    uint32_t free_blocks;
    uint32_t free_inodes;
    uint32_t inode_bitmap_block;
    uint32_t block_bitmap_block;
    uint32_t inode_table_block;
    uint32_t data_block_start;
    uint32_t root_ino;
    uint8_t  _pad[NOVFS_BLOCK_SIZE - 48];
} novfs_sb_t;

typedef struct __attribute__((packed)) {
    uint32_t mode;
    uint32_t uid;
    uint32_t gid;
    uint32_t nlink;
    uint64_t size;
    uint64_t mtime;
    uint32_t blocks[NOVFS_DIRECT_BLKS];
    uint32_t indirect;
    uint32_t double_indirect;
    uint8_t  _pad[NOVFS_INODE_SIZE - 4 - 4 - 4 - 4 - 8 - 8
                  - NOVFS_DIRECT_BLKS * 4 - 4 - 4];
} novfs_inode_t;

typedef struct __attribute__((packed)) {
    uint32_t ino;
    uint8_t  name_len;
    char     name[NOVFS_NAME_MAX + 1];
} novfs_dirent_t;

/* Verify sizes at compile time */
static_assert(sizeof(novfs_sb_t)    == NOVFS_BLOCK_SIZE, "superblock must be 4096 bytes");
static_assert(sizeof(novfs_inode_t) == NOVFS_INODE_SIZE,  "inode must be 128 bytes");
static_assert(sizeof(novfs_dirent_t) == 64,               "dirent must be 64 bytes");

/* ── Image state ──────────────────────────────────────────────────────────── */

typedef struct {
    uint8_t  *data;          /* raw image buffer */
    uint32_t  total_blocks;
    uint32_t  total_inodes;
    uint32_t  inode_table_blocks;
    uint32_t  data_block_start;

    uint32_t  next_ino;      /* next free inode (1-based; 0 = invalid) */
    uint32_t  next_dblk;     /* next free data block (relative to data_block_start) */
} image_t;

/* ── Helper: get block pointer ────────────────────────────────────────────── */

static uint8_t *blk(image_t *img, uint32_t blkno) {
    assert(blkno < img->total_blocks);
    return img->data + (size_t)blkno * NOVFS_BLOCK_SIZE;
}

/* ── Bitmap helpers ───────────────────────────────────────────────────────── */

static void bitmap_set(uint8_t *bm, uint32_t idx) {
    bm[idx / 8] |= (uint8_t)(1u << (idx % 8));
}

/* ── Allocators ──────────────────────────────────────────────────────────── */

static uint32_t alloc_ino(image_t *img) {
    uint32_t ino = img->next_ino++;
    if (ino >= img->total_inodes) {
        fprintf(stderr, "mknovfs: out of inodes (max %u)\n", img->total_inodes);
        exit(1);
    }
    bitmap_set(blk(img, 1), ino);
    return ino;
}

static uint32_t alloc_data_block(image_t *img) {
    uint32_t idx = img->next_dblk++;
    if (img->data_block_start + idx >= img->total_blocks) {
        fprintf(stderr, "mknovfs: out of data blocks\n");
        exit(1);
    }
    bitmap_set(blk(img, 2), idx);
    return img->data_block_start + idx;
}

/* ── Inode table access ───────────────────────────────────────────────────── */

static novfs_inode_t *get_inode(image_t *img, uint32_t ino) {
    /* Inodes are packed linearly starting at block 3 */
    uint32_t byte_off = ino * NOVFS_INODE_SIZE;
    uint32_t blkno    = 3 + byte_off / NOVFS_BLOCK_SIZE;
    uint32_t offset   = byte_off % NOVFS_BLOCK_SIZE;
    return (novfs_inode_t *)(blk(img, blkno) + offset);
}

/* ── Directory helpers ────────────────────────────────────────────────────── */

/* Append a dirent to an open directory (returns the data block it's in).
 * The directory inode tracks how many entries it holds via 'size'. */
static void dir_add_entry(image_t *img, uint32_t dir_ino,
                          uint32_t child_ino, const char *name) {
    novfs_inode_t *inode = get_inode(img, dir_ino);
    uint64_t entry_idx   = inode->size;
    uint64_t blk_idx     = entry_idx / NOVFS_DIRENTS_PER_BLK;
    uint64_t slot        = entry_idx % NOVFS_DIRENTS_PER_BLK;

    if (blk_idx >= NOVFS_DIRECT_BLKS) {
        fprintf(stderr, "mknovfs: directory too large (>%d direct blocks)\n",
                NOVFS_DIRECT_BLKS);
        exit(1);
    }

    /* Allocate a data block for this directory chunk if needed */
    if (inode->blocks[blk_idx] == 0) {
        inode->blocks[blk_idx] = alloc_data_block(img);
    }

    novfs_dirent_t *dents = (novfs_dirent_t *)blk(img, inode->blocks[blk_idx]);
    novfs_dirent_t *d     = &dents[slot];

    size_t namelen = strlen(name);
    if (namelen > NOVFS_NAME_MAX) {
        fprintf(stderr, "mknovfs: filename '%s' exceeds %d characters\n",
                name, NOVFS_NAME_MAX);
        exit(1);
    }

    d->ino      = child_ino;
    d->name_len = (uint8_t)namelen;
    memcpy(d->name, name, namelen + 1);

    inode->size++;
}

/* Create and initialise a directory inode; returns its inode number. */
static uint32_t create_dir(image_t *img, uint32_t parent_ino, uint64_t mtime) {
    uint32_t ino       = alloc_ino(img);
    novfs_inode_t *in  = get_inode(img, ino);

    in->mode  = S_IFDIR_NV | 0755;
    in->uid   = 0;
    in->gid   = 0;
    in->nlink = 2;
    in->size  = 0;
    in->mtime = mtime;

    /* "." and ".." */
    dir_add_entry(img, ino, ino,        ".");
    dir_add_entry(img, ino, parent_ino, "..");

    return ino;
}

/* ── Recursive tree population ────────────────────────────────────────────── */

static void populate_dir(image_t *img, uint32_t dir_ino,
                          const char *host_path);

static void add_file(image_t *img, uint32_t parent_dir_ino,
                     const char *name, const char *host_path,
                     struct stat *st) {
    uint32_t ino       = alloc_ino(img);
    novfs_inode_t *in  = get_inode(img, ino);

    in->mode  = S_IFREG_NV | (st->st_mode & 0777);
    in->uid   = 0;
    in->gid   = 0;
    in->nlink = 1;
    in->size  = (uint64_t)st->st_size;
    in->mtime = (uint64_t)st->st_mtime;

    /* Read file and write into data blocks */
    FILE *f = fopen(host_path, "rb");
    if (!f) {
        fprintf(stderr, "mknovfs: cannot open '%s': %s\n",
                host_path, strerror(errno));
        exit(1);
    }

    uint64_t remaining = (uint64_t)st->st_size;
    uint32_t blk_idx   = 0;

    while (remaining > 0) {
        if (blk_idx >= NOVFS_DIRECT_BLKS) {
            /* Single-indirect not implemented for simplicity */
            fprintf(stderr, "mknovfs: file '%s' too large for direct blocks only\n",
                    host_path);
            exit(1);
        }
        uint32_t data_blk = alloc_data_block(img);
        in->blocks[blk_idx++] = data_blk;

        size_t to_read = (remaining > NOVFS_BLOCK_SIZE)
                         ? NOVFS_BLOCK_SIZE : (size_t)remaining;
        size_t got = fread(blk(img, data_blk), 1, to_read, f);
        if (got != to_read) {
            fprintf(stderr, "mknovfs: read error on '%s'\n", host_path);
            exit(1);
        }
        remaining -= got;
    }
    fclose(f);

    dir_add_entry(img, parent_dir_ino, ino, name);
    printf("  [F] %s/%s (%lu bytes)\n", host_path, name,
           (unsigned long)st->st_size);
}

static void add_subdir(image_t *img, uint32_t parent_dir_ino,
                       const char *name, const char *host_path,
                       struct stat *st) {
    uint32_t sub_ino = create_dir(img, parent_dir_ino,
                                   (uint64_t)st->st_mtime);
    dir_add_entry(img, parent_dir_ino, sub_ino, name);
    printf("  [D] %s/\n", host_path);
    populate_dir(img, sub_ino, host_path);
}

static void populate_dir(image_t *img, uint32_t dir_ino,
                          const char *host_path) {
    DIR *d = opendir(host_path);
    if (!d) {
        fprintf(stderr, "mknovfs: cannot open directory '%s': %s\n",
                host_path, strerror(errno));
        exit(1);
    }

    struct dirent *entry;
    while ((entry = readdir(d)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0) continue;

        /* Build full host path */
        size_t plen = strlen(host_path) + 1 + strlen(entry->d_name) + 1;
        char *full  = malloc(plen);
        if (!full) { perror("malloc"); exit(1); }
        snprintf(full, plen, "%s/%s", host_path, entry->d_name);

        struct stat st;
        if (stat(full, &st) != 0) {
            fprintf(stderr, "mknovfs: stat('%s') failed: %s\n",
                    full, strerror(errno));
            free(full);
            continue;
        }

        if (S_ISREG(st.st_mode)) {
            add_file(img, dir_ino, entry->d_name, full, &st);
        } else if (S_ISDIR(st.st_mode)) {
            add_subdir(img, dir_ino, entry->d_name, full, &st);
        } else {
            fprintf(stderr, "  [skip] %s (not a regular file or directory)\n", full);
        }

        free(full);
    }
    closedir(d);
}

/* ── main ─────────────────────────────────────────────────────────────────── */

int main(int argc, char **argv) {
    if (argc < 3 || argc > 4) {
        fprintf(stderr, "usage: mknovfs <source-dir> <output-image> [size-mb]\n");
        return 1;
    }

    const char *src_dir  = argv[1];
    const char *out_file = argv[2];
    uint32_t    size_mb  = (argc == 4) ? (uint32_t)atoi(argv[3]) : 16;

    if (size_mb < 1 || size_mb > 2048) {
        fprintf(stderr, "mknovfs: invalid size %u MB (must be 1–2048)\n", size_mb);
        return 1;
    }

    /* ── Compute layout ──────────────────────────────────────────────────── */

    uint32_t total_blocks      = size_mb * (1024 * 1024 / NOVFS_BLOCK_SIZE);
    uint32_t total_inodes      = total_blocks / 4;   /* heuristic */
    if (total_inodes < 64)  total_inodes = 64;
    if (total_inodes > 65536) total_inodes = 65536;

    uint32_t inode_table_blocks = (total_inodes * NOVFS_INODE_SIZE
                                   + NOVFS_BLOCK_SIZE - 1) / NOVFS_BLOCK_SIZE;
    uint32_t data_block_start   = 3 + inode_table_blocks;
    uint32_t data_blocks        = total_blocks - data_block_start;

    printf("mknovfs: creating NovFS image\n");
    printf("  source:  %s\n", src_dir);
    printf("  output:  %s\n", out_file);
    printf("  size:    %u MB (%u blocks)\n", size_mb, total_blocks);
    printf("  inodes:  %u (table: %u blocks)\n", total_inodes, inode_table_blocks);
    printf("  data:    %u blocks starting at block %u\n\n",
           data_blocks, data_block_start);

    /* ── Allocate zeroed image buffer ────────────────────────────────────── */

    size_t img_bytes = (size_t)total_blocks * NOVFS_BLOCK_SIZE;
    uint8_t *buf = calloc(1, img_bytes);
    if (!buf) {
        fprintf(stderr, "mknovfs: cannot allocate %zu bytes for image\n", img_bytes);
        return 1;
    }

    image_t img = {
        .data              = buf,
        .total_blocks      = total_blocks,
        .total_inodes      = total_inodes,
        .inode_table_blocks = inode_table_blocks,
        .data_block_start  = data_block_start,
        .next_ino          = 0,   /* 0 = invalid, real allocation starts at 1 */
        .next_dblk         = 0,
    };

    /* Inode 0 is reserved (invalid marker in dirents). Skip it. */
    img.next_ino = 1;

    /* ── Create root directory ────────────────────────────────────────────── */

    /* Root self-references as parent */
    uint32_t root_ino = alloc_ino(&img);
    assert(root_ino == NOVFS_ROOT_INO);

    novfs_inode_t *root_in = get_inode(&img, root_ino);
    root_in->mode  = S_IFDIR_NV | 0755;
    root_in->nlink = 2;
    root_in->size  = 0;
    root_in->mtime = (uint64_t)time(NULL);

    dir_add_entry(&img, root_ino, root_ino, ".");
    dir_add_entry(&img, root_ino, root_ino, "..");

    /* ── Populate from source directory ──────────────────────────────────── */

    populate_dir(&img, root_ino, src_dir);

    /* ── Fill in superblock ──────────────────────────────────────────────── */

    novfs_sb_t *sb = (novfs_sb_t *)blk(&img, 0);
    sb->magic              = NOVFS_MAGIC;
    sb->version            = NOVFS_VERSION;
    sb->block_size         = NOVFS_BLOCK_SIZE;
    sb->total_blocks       = total_blocks;
    sb->total_inodes       = total_inodes;
    sb->free_blocks        = data_blocks - img.next_dblk;
    sb->free_inodes        = total_inodes - img.next_ino;
    sb->inode_bitmap_block = 1;
    sb->block_bitmap_block = 2;
    sb->inode_table_block  = 3;
    sb->data_block_start   = data_block_start;
    sb->root_ino           = NOVFS_ROOT_INO;

    /* ── Write image ─────────────────────────────────────────────────────── */

    FILE *out = fopen(out_file, "wb");
    if (!out) {
        fprintf(stderr, "mknovfs: cannot open '%s' for writing: %s\n",
                out_file, strerror(errno));
        free(buf);
        return 1;
    }

    size_t written = fwrite(buf, 1, img_bytes, out);
    fclose(out);
    free(buf);

    if (written != img_bytes) {
        fprintf(stderr, "mknovfs: write error (wrote %zu of %zu bytes)\n",
                written, img_bytes);
        return 1;
    }

    printf("\nmknovfs: done.\n");
    printf("  %u inodes used, %u free\n", img.next_ino - 1,
           total_inodes - (img.next_ino - 1));
    printf("  %u data blocks used, %u free\n", img.next_dblk,
           data_blocks - img.next_dblk);
    printf("  image written to %s (%u MB)\n", out_file, size_mb);
    return 0;
}
