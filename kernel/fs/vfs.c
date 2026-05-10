#include "fs/vfs.h"
#include "mm/kheap.h"
#include "core/string.h"
#include "core/printk.h"
#include "core/panic.h"

/* ── Mount table ─────────────────────────────────────────────────────────── */

typedef struct {
    char   path[256];
    sb_t  *sb;
    bool   used;
} mount_entry_t;

static mount_entry_t g_mounts[VFS_MAX_MOUNTS];
static inode_t      *g_root_inode = NULL;

void vfs_init(void) {
    memset(g_mounts, 0, sizeof(g_mounts));
    printk(KERN_INFO "VFS: initialised.\n");
}

inode_t *vfs_root(void) {
    return g_root_inode;
}

int vfs_mount(const char *path, sb_t *sb) {
    if (!path || !sb || !sb->root) return -22;   /* -EINVAL */

    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (g_mounts[i].used) continue;
        strncpy(g_mounts[i].path, path, sizeof(g_mounts[i].path) - 1);
        g_mounts[i].sb   = sb;
        g_mounts[i].used = true;
        if (strcmp(path, "/") == 0) {
            g_root_inode = sb->root;
            inode_ref(g_root_inode);
        }
        printk(KERN_INFO "VFS: mounted filesystem at '%s'\n", path);
        return 0;
    }
    return -28;   /* -ENOSPC: mount table full */
}

int vfs_umount(const char *path) {
    for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
        if (!g_mounts[i].used) continue;
        if (strcmp(g_mounts[i].path, path) == 0) {
            if (g_mounts[i].sb->ops && g_mounts[i].sb->ops->destroy)
                g_mounts[i].sb->ops->destroy(g_mounts[i].sb);
            memset(&g_mounts[i], 0, sizeof(g_mounts[i]));
            return 0;
        }
    }
    return -2;   /* -ENOENT: not mounted */
}

/* ── Inode refcounting ───────────────────────────────────────────────────── */

inode_t *inode_alloc(sb_t *sb) {
    inode_t *inode = kzalloc(sizeof(inode_t));
    if (!inode) return NULL;
    inode->refcount = 1;
    inode->sb       = sb;
    inode->nlink    = 1;
    return inode;
}

void inode_ref(inode_t *inode) {
    if (inode) inode->refcount++;
}

void inode_unref(inode_t *inode) {
    if (!inode) return;
    if (--inode->refcount == 0) {
        /* Filesystem can release private data in destroy_inode (not yet wired). */
        kfree(inode);
    }
}

/* ── File lifecycle ──────────────────────────────────────────────────────── */

file_t *file_alloc(void) {
    file_t *f = kzalloc(sizeof(file_t));
    if (!f) return NULL;
    f->refcount = 1;
    return f;
}

void file_ref(file_t *f) {
    if (f) f->refcount++;
}

void file_unref(file_t *f) {
    if (!f) return;
    if (--f->refcount == 0) {
        if (f->ops && f->ops->close) f->ops->close(f);
        if (f->inode) inode_unref(f->inode);
        kfree(f);
    }
}

/* ── Path resolution ─────────────────────────────────────────────────────── *
 *
 * Walk 'path' component by component from the root (or cwd for relative).
 * Returns an inode with refcount +1 on success, NULL on error.
 */
inode_t *vfs_resolve(const char *path) {
    if (!path || !g_root_inode) return NULL;

    inode_t *cur;
    if (*path == '/') {
        cur = g_root_inode;
        inode_ref(cur);
        path++;   /* skip leading slash */
    } else {
        /* Relative path: start from root for now (cwd support Phase 10). */
        cur = g_root_inode;
        inode_ref(cur);
    }

    char component[VFS_NAME_MAX + 1];

    while (*path) {
        /* Extract next component */
        int n = 0;
        while (*path && *path != '/' && n < VFS_NAME_MAX)
            component[n++] = *path++;
        component[n] = '\0';

        /* Skip repeated slashes */
        while (*path == '/') path++;

        if (n == 0 || strcmp(component, ".") == 0) continue;

        if (strcmp(component, "..") == 0) {
            inode_t *parent = cur->parent ? cur->parent : cur;
            inode_ref(parent);
            inode_unref(cur);
            cur = parent;
            continue;
        }

        /* Must be a directory to have children */
        if (!S_ISDIR(cur->mode)) { inode_unref(cur); return NULL; }
        if (!cur->ops || !cur->ops->lookup) { inode_unref(cur); return NULL; }

        /* Check if a sub-filesystem is mounted here first */
        inode_t *next = NULL;
        for (int i = 0; i < VFS_MAX_MOUNTS; i++) {
            if (!g_mounts[i].used) continue;
            if (strcmp(g_mounts[i].path, "/") == 0) continue;
            /* Simple mountpoint check: only exact-path mounts for now. */
        }

        next = cur->ops->lookup(cur, component);
        inode_unref(cur);
        if (!next) return NULL;
        cur = next;
    }

    return cur;
}

/* ── VFS open ────────────────────────────────────────────────────────────── */

file_t *vfs_open(const char *path, int flags, uint32_t mode, int *err) {
    inode_t *inode = vfs_resolve(path);
    if (!inode) {
        if (err) *err = -2;   /* -ENOENT */
        return NULL;
    }

    file_t *f = file_alloc();
    if (!f) {
        inode_unref(inode);
        if (err) *err = -12;
        return NULL;
    }

    f->inode = inode;   /* file_t now owns the inode reference */
    f->pos   = 0;
    f->flags = flags;
    f->ops   = inode->fops;

    if (f->ops && f->ops->open) {
        int ret = f->ops->open(f, inode, flags);
        if (ret < 0) {
            f->inode = NULL;   /* prevent double-unref in file_unref */
            inode_unref(inode);
            kfree(f);
            if (err) *err = ret;
            return NULL;
        }
    }

    if (err) *err = 0;
    return f;
}

/* ── VFS I/O ─────────────────────────────────────────────────────────────── */

ssize_t vfs_read(file_t *f, void *buf, size_t n) {
    if (!f || !f->ops || !f->ops->read) return -9;   /* -EBADF */
    return f->ops->read(f, buf, n);
}

ssize_t vfs_write(file_t *f, const void *buf, size_t n) {
    if (!f || !f->ops || !f->ops->write) return -9;
    return f->ops->write(f, buf, n);
}

int64_t vfs_seek(file_t *f, int64_t offset, int whence) {
    if (!f) return -9;
    if (f->ops && f->ops->seek)
        return f->ops->seek(f, offset, whence);

    /* Generic seek for seekable files (regular files only). */
    int64_t new_pos;
    switch (whence) {
        case SEEK_SET: new_pos = offset; break;
        case SEEK_CUR: new_pos = (int64_t)f->pos + offset; break;
        case SEEK_END:
            if (!f->inode) return -9;
            new_pos = (int64_t)f->inode->size + offset;
            break;
        default: return -22;
    }
    if (new_pos < 0) return -22;
    f->pos = (uint64_t)new_pos;
    return new_pos;
}

int vfs_readdir(file_t *f, dirent_t *out) {
    if (!f || !out) return -22;
    if (f->ops && f->ops->readdir) return f->ops->readdir(f, out);
    if (!f->inode || !f->inode->ops || !f->inode->ops->readdir) return -20; /* -ENOTDIR */
    int ret = f->inode->ops->readdir(f->inode, f->pos, out);
    if (ret > 0) f->pos++;
    return ret;
}
