#include "fs/novfs/novfs.h"
#include "fs/vfs.h"
#include "mm/kheap.h"
#include "core/string.h"
#include "core/printk.h"
#include "core/panic.h"

/* ── Driver state ────────────────────────────────────────────────────────── */

typedef struct {
    novfs_sb_t          disk_sb;    /* cached on-disk superblock */
    novfs_read_block_fn  read_fn;
    novfs_write_block_fn write_fn;
    void                *ctx;
} novfs_priv_t;

/* Per-inode private state */
typedef struct {
    novfs_priv_t *fs;
    uint32_t      ino;              /* 1-based inode number */
    novfs_inode_t disk_inode;       /* cached on-disk inode */
} novfs_inode_priv_t;

/* ── Block I/O helpers ───────────────────────────────────────────────────── */

static int read_block(novfs_priv_t *fs, uint32_t blkno, void *buf) {
    return fs->read_fn(fs->ctx, blkno, buf);
}

/* Read the on-disk inode 'ino' (1-based) into *di. */
static int read_disk_inode(novfs_priv_t *fs, uint32_t ino, novfs_inode_t *di) {
    uint32_t idx   = ino - 1;   /* 0-based */
    uint32_t inodes_per_block = NOVFS_BLOCK_SIZE / NOVFS_INODE_SIZE;
    uint32_t blk   = fs->disk_sb.inode_table_block + idx / inodes_per_block;
    uint32_t off   = (idx % inodes_per_block) * NOVFS_INODE_SIZE;

    uint8_t buf[NOVFS_BLOCK_SIZE];
    if (read_block(fs, blk, buf) < 0) return -5;   /* -EIO */
    memcpy(di, buf + off, sizeof(novfs_inode_t));
    return 0;
}

/* Translate a file block index to a disk block number (direct only for now). */
static uint32_t get_data_block(novfs_priv_t *fs, const novfs_inode_t *di,
                                uint32_t file_blk) {
    if (file_blk < NOVFS_DIRECT_BLKS)
        return di->blocks[file_blk];

    /* Single indirect */
    if (file_blk < NOVFS_DIRECT_BLKS + NOVFS_BLOCK_SIZE / 4) {
        uint32_t idx = file_blk - NOVFS_DIRECT_BLKS;
        uint32_t indir_buf[NOVFS_BLOCK_SIZE / 4];
        if (read_block(fs, di->indirect, indir_buf) < 0) return 0;
        return indir_buf[idx];
    }

    /* Double indirect not yet implemented */
    return 0;
}

/* ── File ops for regular files ──────────────────────────────────────────── */

static ssize_t novfs_file_read(file_t *f, void *buf, size_t n) {
    novfs_inode_priv_t *priv = (novfs_inode_priv_t *)f->inode->private;
    if (!priv) return -5;

    uint64_t size = f->inode->size;
    if (f->pos >= size) return 0;

    size_t avail = (size_t)(size - f->pos);
    size_t count = (n < avail) ? n : avail;
    size_t done  = 0;

    uint8_t blkbuf[NOVFS_BLOCK_SIZE];

    while (done < count) {
        uint32_t file_blk  = (uint32_t)(f->pos / NOVFS_BLOCK_SIZE);
        uint32_t blk_off   = (uint32_t)(f->pos % NOVFS_BLOCK_SIZE);
        uint32_t disk_blk  = get_data_block(priv->fs, &priv->disk_inode, file_blk);
        if (!disk_blk) break;

        if (read_block(priv->fs, disk_blk, blkbuf) < 0) break;

        size_t chunk = NOVFS_BLOCK_SIZE - blk_off;
        if (chunk > count - done) chunk = count - done;
        memcpy((uint8_t *)buf + done, blkbuf + blk_off, chunk);
        done    += chunk;
        f->pos  += chunk;
    }

    return (ssize_t)done;
}

static int64_t novfs_file_seek(file_t *f, int64_t off, int whence) {
    int64_t new_pos;
    switch (whence) {
        case SEEK_SET: new_pos = off; break;
        case SEEK_CUR: new_pos = (int64_t)f->pos + off; break;
        case SEEK_END: new_pos = (int64_t)f->inode->size + off; break;
        default: return -22;
    }
    if (new_pos < 0) return -22;
    f->pos = (uint64_t)new_pos;
    return new_pos;
}

static const file_ops_t novfs_file_fops = {
    .read = novfs_file_read,
    .seek = novfs_file_seek,
};

/* ── Directory ops ───────────────────────────────────────────────────────── */

static inode_t *novfs_inode_from_disk(sb_t *sb, novfs_priv_t *fs,
                                      uint32_t ino);

static inode_t *novfs_lookup(inode_t *dir, const char *name) {
    novfs_inode_priv_t *priv = (novfs_inode_priv_t *)dir->private;
    novfs_priv_t *fs = priv->fs;
    const novfs_inode_t *di = &priv->disk_inode;

    uint32_t nblocks = (uint32_t)((di->size + NOVFS_BLOCK_SIZE - 1) / NOVFS_BLOCK_SIZE);
    novfs_dirent_t blk[NOVFS_DIRENTS_PER_BLOCK];

    for (uint32_t b = 0; b < nblocks; b++) {
        uint32_t disk_blk = get_data_block(fs, di, b);
        if (!disk_blk) break;
        if (read_block(fs, disk_blk, blk) < 0) continue;

        for (uint32_t i = 0; i < NOVFS_DIRENTS_PER_BLOCK; i++) {
            if (!blk[i].ino) continue;
            if (strncmp(blk[i].name, name, NOVFS_NAME_MAX) == 0)
                return novfs_inode_from_disk(dir->sb, fs, blk[i].ino);
        }
    }
    return NULL;
}

static int novfs_inode_readdir(inode_t *dir, uint64_t pos, dirent_t *out) {
    novfs_inode_priv_t *priv = (novfs_inode_priv_t *)dir->private;
    novfs_priv_t *fs = priv->fs;
    const novfs_inode_t *di = &priv->disk_inode;

    uint32_t nblocks = (uint32_t)((di->size + NOVFS_BLOCK_SIZE - 1) / NOVFS_BLOCK_SIZE);
    novfs_dirent_t blkbuf[NOVFS_DIRENTS_PER_BLOCK];
    uint64_t idx = 0;

    for (uint32_t b = 0; b < nblocks; b++) {
        uint32_t disk_blk = get_data_block(fs, di, b);
        if (!disk_blk) break;
        if (read_block(fs, disk_blk, blkbuf) < 0) continue;

        for (uint32_t i = 0; i < NOVFS_DIRENTS_PER_BLOCK; i++) {
            if (!blkbuf[i].ino) continue;
            if (idx == pos) {
                out->ino = blkbuf[i].ino;
                strncpy(out->name, blkbuf[i].name, VFS_NAME_MAX);
                /* To know the type we'd need another disk read; DT_UNKNOWN is OK. */
                out->type = DT_UNKNOWN;
                return 1;
            }
            idx++;
        }
    }
    return 0;   /* end of directory */
}

static const inode_ops_t novfs_dir_iops = {
    .lookup  = novfs_lookup,
    .readdir = novfs_inode_readdir,
};

/* ── Inode instantiation ─────────────────────────────────────────────────── */

static inode_t *novfs_inode_from_disk(sb_t *sb, novfs_priv_t *fs,
                                      uint32_t ino) {
    novfs_inode_t di;
    if (read_disk_inode(fs, ino, &di) < 0) return NULL;

    inode_t *inode = inode_alloc(sb);
    if (!inode) return NULL;

    inode->ino   = ino;
    inode->mode  = di.mode;
    inode->uid   = di.uid; inode->gid = di.gid;
    inode->nlink = di.nlink;
    inode->size  = di.size;
    inode->mtime = di.mtime;

    novfs_inode_priv_t *priv = kzalloc(sizeof(novfs_inode_priv_t));
    if (!priv) { kfree(inode); return NULL; }
    priv->fs  = fs;
    priv->ino = ino;
    memcpy(&priv->disk_inode, &di, sizeof(di));
    inode->private = priv;

    if (S_ISDIR(di.mode)) {
        inode->ops  = &novfs_dir_iops;
        inode->fops = NULL;
    } else {
        inode->ops  = NULL;
        inode->fops = &novfs_file_fops;
    }

    return inode;
}

/* ── Superblock lifecycle ─────────────────────────────────────────────────── */

static void novfs_sb_destroy(sb_t *sb) {
    if (sb->private) kfree(sb->private);
}

static const sb_ops_t novfs_sb_ops = { .destroy = novfs_sb_destroy };

/* ── Public: novfs_mount ─────────────────────────────────────────────────── */

sb_t *novfs_mount(novfs_read_block_fn read_fn,
                  novfs_write_block_fn write_fn,
                  void *ctx) {
    /* Read and validate the superblock */
    novfs_sb_t disk_sb;
    if (read_fn(ctx, 0, &disk_sb) < 0) return NULL;

    if (disk_sb.magic != NOVFS_MAGIC) {
        printk(KERN_ERR "novfs: bad magic 0x%x (expected 0x%x)\n",
               disk_sb.magic, NOVFS_MAGIC);
        return NULL;
    }
    if (disk_sb.version != NOVFS_VERSION) {
        printk(KERN_ERR "novfs: unsupported version %u\n", disk_sb.version);
        return NULL;
    }

    novfs_priv_t *priv = kzalloc(sizeof(novfs_priv_t));
    if (!priv) return NULL;
    memcpy(&priv->disk_sb, &disk_sb, sizeof(disk_sb));
    priv->read_fn  = read_fn;
    priv->write_fn = write_fn;
    priv->ctx      = ctx;

    sb_t *sb = kzalloc(sizeof(sb_t));
    if (!sb) { kfree(priv); return NULL; }
    sb->ops     = &novfs_sb_ops;
    sb->private = priv;

    /* Instantiate the root inode */
    inode_t *root = novfs_inode_from_disk(sb, priv, NOVFS_ROOT_INO);
    if (!root) {
        kfree(priv); kfree(sb);
        return NULL;
    }
    root->parent = NULL;
    sb->root = root;

    printk(KERN_INFO "novfs: mounted (%u blocks, %u inodes, %u free blocks)\n",
           disk_sb.total_blocks, disk_sb.total_inodes, disk_sb.free_blocks);
    return sb;
}
