#ifndef _NOVOS_VFS_H_
#define _NOVOS_VFS_H_

#include "novos.h"

/* ── Virtual File System ─────────────────────────────────────────────────── *
 *
 * NovOS VFS provides a uniform interface over multiple filesystem
 * implementations (initrd, NovFS, procfs, pipes).  The design follows
 * the classic UNIX VFS model:
 *
 *   superblock — represents a mounted filesystem instance
 *   inode      — represents one file or directory (filesystem object)
 *   file       — represents one open file description (position + flags)
 *   dentry     — links a name component to an inode (path resolution cache)
 *
 * Calling convention for ops tables:
 *   - Functions return 0 on success, -errno on failure.
 *   - ssize_t functions return bytes transferred (≥0) or -errno.
 *   - Pointer-returning functions return NULL on failure.
 *   - All pointer args are non-NULL unless noted.
 */

/* ── Open flags (Linux-compatible) ───────────────────────────────────────── */

#define O_RDONLY   0
#define O_WRONLY   1
#define O_RDWR     2
#define O_CREAT    0100
#define O_EXCL     0200
#define O_TRUNC    01000
#define O_APPEND   02000
#define O_NONBLOCK 04000
#define O_DIRECTORY 0200000

/* ── Seek whence values ───────────────────────────────────────────────────── */

#define SEEK_SET  0
#define SEEK_CUR  1
#define SEEK_END  2

/* ── File type and mode bits (POSIX) ─────────────────────────────────────── */

#define S_IFMT    0170000
#define S_IFSOCK  0140000
#define S_IFLNK   0120000
#define S_IFREG   0100000
#define S_IFBLK   0060000
#define S_IFDIR   0040000
#define S_IFCHR   0020000
#define S_IFIFO   0010000

#define S_ISREG(m)  (((m) & S_IFMT) == S_IFREG)
#define S_ISDIR(m)  (((m) & S_IFMT) == S_IFDIR)
#define S_ISLNK(m)  (((m) & S_IFMT) == S_IFLNK)
#define S_ISFIFO(m) (((m) & S_IFMT) == S_IFIFO)

/* Default mode bits */
#define S_IRWXU  00700   /* owner: read/write/execute */
#define S_IRUSR  00400
#define S_IWUSR  00200
#define S_IXUSR  00100
#define S_IRWXG  00070   /* group */
#define S_IRWXO  00007   /* others */

/* ── Directory entry type (DT_*) ─────────────────────────────────────────── */

#define DT_UNKNOWN  0
#define DT_FIFO     1
#define DT_CHR      2
#define DT_DIR      4
#define DT_BLK      6
#define DT_REG      8
#define DT_LNK     10
#define DT_SOCK    12

/* ── dirent — returned by readdir() ──────────────────────────────────────── */

#define VFS_NAME_MAX  255

typedef struct {
    uint64_t  ino;
    uint8_t   type;
    char      name[VFS_NAME_MAX + 1];
} dirent_t;

/* ── Forward declarations ────────────────────────────────────────────────── */

struct vfs_inode;
struct file;
struct superblock;

/* ── Operations tables ───────────────────────────────────────────────────── */

typedef struct file_ops {
    /* Called when a file_t is first opened (optional). */
    int     (*open)(struct file *f, struct vfs_inode *inode, int flags);
    /* Called when the last reference to the file_t is dropped. */
    void    (*close)(struct file *f);
    /* Read up to 'n' bytes at current position into 'buf'. */
    ssize_t (*read)(struct file *f, void *buf, size_t n);
    /* Write 'n' bytes from 'buf' at current position. */
    ssize_t (*write)(struct file *f, const void *buf, size_t n);
    /* Reposition f->pos.  Returns new position or -errno. */
    int64_t (*seek)(struct file *f, int64_t offset, int whence);
    /* Fill *out with next directory entry; advances position.
     * Returns 1 if an entry was returned, 0 at end-of-directory, -errno. */
    int     (*readdir)(struct file *f, dirent_t *out);
} file_ops_t;

typedef struct inode_ops {
    /* Look up child named 'name' in directory 'dir'.
     * Returns new inode reference on success, NULL on failure. */
    struct vfs_inode *(*lookup)(struct vfs_inode *dir, const char *name);
    /* Populate *out with the pos-th directory entry.  Returns 1 found / 0 end / -errno. */
    int (*readdir)(struct vfs_inode *dir, uint64_t pos, dirent_t *out);
    /* Create regular file.  Returns 0 or -errno. */
    int (*create)(struct vfs_inode *dir, const char *name, uint32_t mode);
    /* Create directory. */
    int (*mkdir)(struct vfs_inode *dir, const char *name, uint32_t mode);
    /* Remove file/empty-directory. */
    int (*unlink)(struct vfs_inode *dir, const char *name);
} inode_ops_t;

typedef struct sb_ops {
    /* Release all resources held by this superblock. */
    void (*destroy)(struct superblock *sb);
} sb_ops_t;

/* ── inode ───────────────────────────────────────────────────────────────── */

typedef struct vfs_inode {
    uint64_t              ino;      /* filesystem-unique inode number */
    uint32_t              mode;     /* S_IFDIR | S_IFREG | permissions */
    uint32_t              uid, gid;
    uint32_t              nlink;
    uint64_t              size;
    uint64_t              mtime;    /* modification time (Unix seconds) */
    uint32_t              refcount;
    struct vfs_inode     *parent;   /* parent dir inode (NULL for root) */
    const inode_ops_t    *ops;      /* directory/namespace operations */
    const file_ops_t     *fops;     /* default file ops used on open() */
    void                 *private;  /* filesystem-private state */
    struct superblock    *sb;       /* owning superblock */
} inode_t;

/* ── file — open file description ───────────────────────────────────────── */

typedef struct file {
    inode_t           *inode;
    uint64_t           pos;
    int                flags;
    const file_ops_t  *ops;
    void              *private;  /* filesystem- or driver-private */
    uint32_t           refcount;
} file_t;

/* ── superblock — mounted filesystem instance ────────────────────────────── */

typedef struct superblock {
    inode_t          *root;     /* root inode of this FS */
    const sb_ops_t   *ops;
    void             *private;  /* filesystem-private state */
} sb_t;

/* ── VFS mount table ─────────────────────────────────────────────────────── */

#define VFS_MAX_MOUNTS  16

/* ── API ─────────────────────────────────────────────────────────────────── */

/* Initialise the VFS (call once during boot before any mount). */
void     vfs_init(void);

/* Mount 'sb' at 'path' (e.g., "/", "/proc").  Returns 0 or -errno. */
int      vfs_mount(const char *path, sb_t *sb);
int      vfs_umount(const char *path);

/* Resolve 'path' to its inode (caller owns one reference). */
inode_t *vfs_resolve(const char *path);

/* Open 'path', returning a new file_t (refcount=1).  Returns NULL on error.
 * The error code is stored in *err if err != NULL. */
file_t  *vfs_open(const char *path, int flags, uint32_t mode, int *err);

/* Read/write/seek/close through an open file_t. */
ssize_t  vfs_read(file_t *f, void *buf, size_t n);
ssize_t  vfs_write(file_t *f, const void *buf, size_t n);
int64_t  vfs_seek(file_t *f, int64_t offset, int whence);
int      vfs_readdir(file_t *f, dirent_t *out);

/* Increment / decrement file refcount; frees on last drop. */
void     file_ref(file_t *f);
void     file_unref(file_t *f);

/* Allocate a bare file_t (refcount=1, caller fills ops/private). */
file_t  *file_alloc(void);

/* Inode reference counting. */
void     inode_ref(inode_t *inode);
void     inode_unref(inode_t *inode);

/* Allocate a blank inode with refcount=1. */
inode_t *inode_alloc(sb_t *sb);

/* Return the root inode of the currently-mounted root filesystem. */
inode_t *vfs_root(void);

#endif /* _NOVOS_VFS_H_ */
