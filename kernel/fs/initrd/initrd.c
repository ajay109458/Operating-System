#include "fs/initrd/initrd.h"
#include "fs/initrd/cpio.h"
#include "fs/vfs.h"
#include "mm/kheap.h"
#include "core/string.h"
#include "core/printk.h"
#include "core/panic.h"

/* ── In-memory directory entry ───────────────────────────────────────────── */

#define INITRD_NAME_MAX  VFS_NAME_MAX

typedef struct initrd_dent {
    char              name[INITRD_NAME_MAX + 1];
    inode_t          *inode;
    struct initrd_dent *next;   /* sibling link within parent directory */
} initrd_dent_t;

/* Per-inode private data */
typedef struct {
    const void    *data;        /* pointer into CPIO archive (NULL for dirs) */
    uint64_t       size;
    initrd_dent_t *children;   /* linked list of dir entries (dirs only) */
} initrd_inode_priv_t;

/* ── File operations for regular files ──────────────────────────────────── */

static ssize_t initrd_file_read(file_t *f, void *buf, size_t n) {
    initrd_inode_priv_t *priv = (initrd_inode_priv_t *)f->inode->private;
    if (!priv || !priv->data) return 0;

    uint64_t size = priv->size;
    if (f->pos >= size) return 0;

    size_t avail = (size_t)(size - f->pos);
    size_t count = (n < avail) ? n : avail;
    memcpy(buf, (const uint8_t *)priv->data + f->pos, count);
    f->pos += count;
    return (ssize_t)count;
}

static int64_t initrd_file_seek(file_t *f, int64_t off, int whence) {
    initrd_inode_priv_t *priv = (initrd_inode_priv_t *)f->inode->private;
    uint64_t size = priv ? priv->size : 0;
    int64_t new_pos;
    switch (whence) {
        case SEEK_SET: new_pos = off; break;
        case SEEK_CUR: new_pos = (int64_t)f->pos + off; break;
        case SEEK_END: new_pos = (int64_t)size + off; break;
        default: return -22;
    }
    if (new_pos < 0) return -22;
    f->pos = (uint64_t)new_pos;
    return new_pos;
}

static const file_ops_t initrd_file_fops = {
    .read = initrd_file_read,
    .seek = initrd_file_seek,
};

/* ── Directory readdir ───────────────────────────────────────────────────── */

static int initrd_readdir(file_t *f, dirent_t *out) {
    initrd_inode_priv_t *priv = (initrd_inode_priv_t *)f->inode->private;
    if (!priv) return -20;   /* -ENOTDIR */

    /* "." and ".." are always entries 0 and 1 */
    if (f->pos == 0) {
        out->ino  = f->inode->ino;
        out->type = DT_DIR;
        out->name[0] = '.'; out->name[1] = '\0';
        f->pos++;
        return 1;
    }
    if (f->pos == 1) {
        inode_t *par = f->inode->parent ? f->inode->parent : f->inode;
        out->ino  = par->ino;
        out->type = DT_DIR;
        out->name[0] = '.'; out->name[1] = '.'; out->name[2] = '\0';
        f->pos++;
        return 1;
    }

    /* Walk the children list to find the (pos-2)-th entry */
    uint64_t idx = f->pos - 2;
    initrd_dent_t *d = priv->children;
    for (uint64_t i = 0; d && i < idx; i++) d = d->next;
    if (!d) return 0;   /* end of directory */

    out->ino  = d->inode->ino;
    out->type = S_ISDIR(d->inode->mode) ? DT_DIR : DT_REG;
    strncpy(out->name, d->name, VFS_NAME_MAX);
    f->pos++;
    return 1;
}

static const file_ops_t initrd_dir_fops = {
    .readdir = initrd_readdir,
};

/* ── Inode operations ────────────────────────────────────────────────────── */

static inode_t *initrd_lookup(inode_t *dir, const char *name) {
    initrd_inode_priv_t *priv = (initrd_inode_priv_t *)dir->private;
    if (!priv) return NULL;

    for (initrd_dent_t *d = priv->children; d; d = d->next) {
        if (strcmp(d->name, name) == 0) {
            inode_ref(d->inode);
            return d->inode;
        }
    }
    return NULL;
}

static int initrd_inode_readdir(inode_t *dir, uint64_t pos, dirent_t *out) {
    initrd_inode_priv_t *priv = (initrd_inode_priv_t *)dir->private;
    if (!priv) return -20;

    if (pos == 0) {
        out->ino = dir->ino; out->type = DT_DIR;
        out->name[0] = '.'; out->name[1] = '\0';
        return 1;
    }
    if (pos == 1) {
        inode_t *par = dir->parent ? dir->parent : dir;
        out->ino = par->ino; out->type = DT_DIR;
        out->name[0] = '.'; out->name[1] = '.'; out->name[2] = '\0';
        return 1;
    }

    uint64_t idx = pos - 2;
    initrd_dent_t *d = priv->children;
    for (uint64_t i = 0; d && i < idx; i++) d = d->next;
    if (!d) return 0;

    out->ino  = d->inode->ino;
    out->type = S_ISDIR(d->inode->mode) ? DT_DIR : DT_REG;
    strncpy(out->name, d->name, VFS_NAME_MAX);
    return 1;
}

static const inode_ops_t initrd_dir_iops = {
    .lookup  = initrd_lookup,
    .readdir = initrd_inode_readdir,
};

/* ── Superblock lifecycle ─────────────────────────────────────────────────── */

static void initrd_sb_destroy(sb_t *sb) {
    (void)sb;
    /* In-memory inodes are allocated from the kernel heap.  A full teardown
     * would walk the tree and kfree each inode+private.  For educational
     * purposes we skip this (initrd is never unmounted in practice). */
}

static const sb_ops_t initrd_sb_ops = {
    .destroy = initrd_sb_destroy,
};

/* ── Helper: find or create a directory inode by path ───────────────────── */

static inode_t *find_or_create_dir(sb_t *sb, inode_t *root,
                                   const char *path) {
    /* path is relative to root, e.g. "usr/bin" */
    if (!path || !*path || strcmp(path, ".") == 0) return root;

    inode_t *cur = root;
    inode_ref(cur);

    char buf[256];
    strncpy(buf, path, sizeof(buf) - 1);
    char *tok = buf;

    while (*tok) {
        char *slash = strchr(tok, '/');
        if (slash) *slash = '\0';

        /* Look for this component */
        inode_t *next = initrd_lookup(cur, tok);
        if (!next) {
            /* Create new directory inode */
            inode_t *dir = inode_alloc(sb);
            if (!dir) { inode_unref(cur); return NULL; }
            dir->mode   = S_IFDIR | 0755;
            dir->parent = cur;
            dir->ops    = &initrd_dir_iops;
            dir->fops   = &initrd_dir_fops;
            dir->ino    = (uint64_t)(uintptr_t)dir;   /* unique: use pointer */

            initrd_inode_priv_t *priv = kzalloc(sizeof(initrd_inode_priv_t));
            if (!priv) { kfree(dir); inode_unref(cur); return NULL; }
            dir->private = priv;

            /* Insert into parent's child list */
            initrd_inode_priv_t *par_priv = (initrd_inode_priv_t *)cur->private;
            initrd_dent_t *dent = kzalloc(sizeof(initrd_dent_t));
            if (!dent) { kfree(priv); kfree(dir); inode_unref(cur); return NULL; }
            strncpy(dent->name, tok, INITRD_NAME_MAX);
            dent->inode = dir;
            inode_ref(dir);
            dent->next  = par_priv->children;
            par_priv->children = dent;

            next = dir;
            inode_ref(next);
        }
        inode_unref(cur);
        cur = next;

        if (slash) tok = slash + 1;
        else break;
    }
    return cur;
}

/* ── Public: initrd_mount ────────────────────────────────────────────────── */

sb_t *initrd_mount(const void *data, size_t size) {
    if (!data || size < sizeof(cpio_newc_hdr_t)) return NULL;

    sb_t *sb = kzalloc(sizeof(sb_t));
    if (!sb) return NULL;
    sb->ops = &initrd_sb_ops;

    /* Create root inode */
    inode_t *root = inode_alloc(sb);
    if (!root) { kfree(sb); return NULL; }
    root->mode    = S_IFDIR | 0755;
    root->ino     = 1;
    root->parent  = NULL;
    root->ops     = &initrd_dir_iops;
    root->fops    = &initrd_dir_fops;

    initrd_inode_priv_t *root_priv = kzalloc(sizeof(initrd_inode_priv_t));
    if (!root_priv) { kfree(root); kfree(sb); return NULL; }
    root->private = root_priv;
    sb->root = root;

    /* Walk the CPIO archive and build the inode tree */
    cpio_iter_t iter;
    cpio_iter_init(&iter, data, size);
    cpio_entry_t entry;
    uint32_t file_count = 0;

    while (cpio_iter_next(&iter, &entry)) {
        const char *name = entry.name;

        /* Strip leading "./" if present */
        if (name[0] == '.' && name[1] == '/') name += 2;
        /* Skip "." itself */
        if (!*name || strcmp(name, ".") == 0) continue;

        /* Split into directory part and filename */
        const char *slash = strrchr(name, '/');
        const char *fname = slash ? slash + 1 : name;
        char dirpart[256] = {0};
        if (slash) {
            size_t dlen = (size_t)(slash - name);
            if (dlen >= sizeof(dirpart)) dlen = sizeof(dirpart) - 1;
            memcpy(dirpart, name, dlen);
        }

        /* Find or create the parent directory inode */
        inode_t *parent = find_or_create_dir(sb, root, dirpart);
        if (!parent) continue;

        if (S_ISDIR(entry.mode)) {
            /* Directory — ensure it exists (find_or_create_dir handles it).
             * find_or_create_dir already returned it, just unref and continue. */
            /* But if dirpart was empty and fname == name, we need to create
             * the directory in root */
            if (!slash) {
                /* Top-level directory — make sure it exists in root */
                inode_t *existing = initrd_lookup(parent, fname);
                if (existing) {
                    inode_unref(existing);
                } else {
                    inode_t *dir = inode_alloc(sb);
                    dir->mode    = (uint32_t)entry.mode;
                    dir->uid     = entry.uid; dir->gid = entry.gid;
                    dir->mtime   = entry.mtime;
                    dir->ino     = entry.ino ? entry.ino : (uint64_t)(uintptr_t)dir;
                    dir->parent  = parent;
                    dir->ops     = &initrd_dir_iops;
                    dir->fops    = &initrd_dir_fops;
                    initrd_inode_priv_t *priv = kzalloc(sizeof(initrd_inode_priv_t));
                    dir->private = priv;
                    initrd_dent_t *d = kzalloc(sizeof(initrd_dent_t));
                    strncpy(d->name, fname, INITRD_NAME_MAX);
                    d->inode = dir; inode_ref(dir);
                    initrd_inode_priv_t *pp = (initrd_inode_priv_t *)parent->private;
                    d->next = pp->children; pp->children = d;
                }
            }
            inode_unref(parent);
            continue;
        }

        /* Regular file — create inode */
        inode_t *inode = inode_alloc(sb);
        if (!inode) { inode_unref(parent); continue; }
        inode->mode    = (uint32_t)entry.mode;
        inode->uid     = entry.uid; inode->gid = entry.gid;
        inode->size    = entry.filesize;
        inode->mtime   = entry.mtime;
        inode->ino     = entry.ino ? entry.ino : (uint64_t)(uintptr_t)inode;
        inode->parent  = parent;
        inode->ops     = NULL;   /* regular files have no inode ops */
        inode->fops    = &initrd_file_fops;

        initrd_inode_priv_t *priv = kzalloc(sizeof(initrd_inode_priv_t));
        if (!priv) { kfree(inode); inode_unref(parent); continue; }
        priv->data   = entry.data;
        priv->size   = entry.filesize;
        inode->private = priv;

        /* Add to parent directory */
        initrd_dent_t *dent = kzalloc(sizeof(initrd_dent_t));
        if (!dent) { kfree(priv); kfree(inode); inode_unref(parent); continue; }
        strncpy(dent->name, fname, INITRD_NAME_MAX);
        dent->inode = inode; inode_ref(inode);
        initrd_inode_priv_t *par_priv = (initrd_inode_priv_t *)parent->private;
        dent->next  = par_priv->children;
        par_priv->children = dent;

        inode_unref(parent);
        file_count++;
    }

    printk(KERN_INFO "initrd: mounted %u files from CPIO archive (%zu bytes)\n",
           file_count, size);
    return sb;
}
