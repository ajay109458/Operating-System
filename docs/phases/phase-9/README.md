# Phase 9 — Virtual Filesystem (VFS) + initrd + NovFS + procfs

## What we are building

A kernel needs to present a unified, location-transparent view of storage to
user processes. Phase 9 delivers four layered pieces:

| Sublabel | Component | Role |
|----------|-----------|------|
| 9A | VFS core | Path resolution, inode/file object lifecycle |
| 9B | initrd / CPIO | In-memory root filesystem loaded by the bootloader |
| 9C | NovFS | NovOS's native on-disk filesystem |
| 9D | procfs | Virtual /proc exposing live kernel state |

After Phase 9 the kernel can open, read, and write files via the same
`sys_read`/`sys_write`/`sys_open` interface regardless of which filesystem
backs the path.

---

## 9A — VFS Core

### Object model

```
superblock (sb_t)
  └── root inode (inode_t)
        └── inode_ops_t   lookup / readdir / create / mkdir / unlink
              └── file_t  (per-open-call)
                    └── file_ops_t  open / close / read / write / seek / readdir
```

Each kernel object is reference-counted:
- `inode_ref` / `inode_unref` — the inode is freed when its refcount reaches 0
- `file_ref`  / `file_unref`  — unref calls the close op, then unref's the inode

### Mount table

`vfs_mount(path, sb_t *)` registers a superblock at a mount point. The mount
table holds up to 16 entries and is checked on every path resolution:

```c
typedef struct {
    char   path[128];
    sb_t  *sb;
} mount_entry_t;

static mount_entry_t g_mounts[VFS_MAX_MOUNTS];
```

### Path resolution — `vfs_resolve`

```
vfs_resolve("/proc/1/status")
  1. Find deepest matching mount point → "/proc"
  2. Strip mount prefix → "1/status"
  3. Walk components from mount root:
       "1"      → root->ops->lookup(root, "1")    → PID dir inode
       "status" → piddir->ops->lookup(pid, "status") → file inode
  4. Return final inode (caller must inode_unref when done)
```

Special cases:
- `""` or `"/"` → mount root inode
- `".."` → `inode->parent` (set at creation time by each filesystem driver)

### file_t lifecycle

```c
file_t *f = file_alloc();
f->inode = inode_ref(inode);
f->pos   = 0;
f->flags = flags;
/* ... call f->ops->open if present ... */

/* later: */
file_unref(f);  /* → close op → inode_unref → possibly free inode */
```

---

## 9B — initrd and CPIO format

### Why CPIO

CPIO (Copy In / Copy Out) `newc` format is supported natively by Linux's
`gen_init_cpio` and most initramfs tooling, making it easy to create test
archives with standard tools:

```sh
find sysroot/ | cpio -o -H newc > initrd.cpio
```

### CPIO newc on-disk structure

Each file is preceded by a 110-byte ASCII hex header:

```
magic[6]      "070701"
ino[8]        hex inode number
mode[8]       hex mode bits
uid[8] gid[8]
nlink[8]
mtime[8]
filesize[8]   hex file size in bytes
devmajor[8] devminor[8] rdevmajor[8] rdevminor[8]
namesize[8]   hex (includes NUL terminator)
check[8]      "00000000"
```

Immediately after the header:
- Filename (`namesize` bytes, NUL-terminated)
- Padding to 4-byte alignment **from the start of the header**
- File data (`filesize` bytes)
- Padding to 4-byte alignment **from the start of the data**

The archive ends with a special entry whose filename is `"TRAILER!!!"`.

### Kernel CPIO iterator (`fs/initrd/cpio.c`)

```c
cpio_iter_t it;
cpio_entry_t entry;

cpio_iter_init(&it, archive_data, archive_size);
while (cpio_iter_next(&it, &entry) == 0) {
    /* entry.name     = filename */
    /* entry.data     = pointer into archive (zero-copy) */
    /* entry.filesize = size in bytes */
    /* entry.mode     = POSIX mode bits */
}
```

### initrd VFS driver (`fs/initrd/initrd.c`)

`initrd_mount(data, size)` parses the entire CPIO archive once and builds an
in-memory inode tree. File inodes store a direct pointer into the CPIO data
buffer — there is no copy on open.

Directory structure is reconstructed by splitting each entry's pathname on `/`
and calling `find_or_create_dir` for intermediate components.

```
CPIO entry: "usr/lib/libc.so"
  find_or_create_dir("usr")        → dir inode
  find_or_create_dir("usr/lib")    → dir inode (child of "usr")
  create file inode for "libc.so"  → child of "usr/lib"
```

Zero-copy file read:

```c
static ssize_t initrd_file_read(file_t *f, void *buf, size_t n) {
    initrd_inode_priv_t *priv = f->inode->private;
    if (f->pos >= priv->size) return 0;           /* EOF */
    size_t avail = priv->size - f->pos;
    size_t count = (n < avail) ? n : avail;
    memcpy(buf, (uint8_t *)priv->data + f->pos, count);
    f->pos += count;
    return (ssize_t)count;
}
```

---

## 9C — NovFS

### On-disk layout

```
Block 0          Superblock  (4096 bytes)
Block 1          Inode bitmap (1 bit per inode)
Block 2          Data block bitmap (1 bit per block)
Blocks 3..N      Inode table  (128 bytes × total_inodes)
Blocks N+1..     Data blocks  (4096 bytes each)
```

The root directory is always inode 1.

### Superblock (block 0)

```c
typedef struct PACKED {
    uint32_t magic;               /* 0x4E6F7653 "NovS" */
    uint32_t version;             /* 1 */
    uint32_t block_size;          /* 4096 */
    uint32_t total_blocks;
    uint32_t total_inodes;
    uint32_t free_blocks;
    uint32_t free_inodes;
    uint32_t inode_bitmap_block;  /* 1 */
    uint32_t block_bitmap_block;  /* 2 */
    uint32_t inode_table_block;   /* 3 */
    uint32_t data_block_start;    /* 3 + ceil(inodes*128/4096) */
    uint32_t root_ino;            /* 1 */
    uint8_t  _pad[4096 - 48];
} novfs_sb_t;
```

### On-disk inode (128 bytes)

```c
typedef struct PACKED {
    uint32_t mode;                       /* S_IFREG | S_IFDIR | perms */
    uint32_t uid, gid;
    uint32_t nlink;
    uint64_t size;                       /* bytes */
    uint64_t mtime;
    uint32_t blocks[10];                 /* direct block numbers */
    uint32_t indirect;                   /* single-indirect block */
    uint32_t double_indirect;
    uint8_t  _pad[...];
} novfs_inode_t;
```

Maximum file size with only direct blocks: 10 × 4096 = 40 KB.
With single indirect: 10 × 4096 + 1024 × 4096 ≈ 4 MB.

### Directory entries (64 bytes each)

```c
typedef struct PACKED {
    uint32_t ino;          /* 0 = deleted slot */
    uint8_t  name_len;
    char     name[59];     /* 58 usable + NUL */
} novfs_dirent_t;
```

Each 4096-byte block holds 64 directory entries.

### NovFS kernel driver (`fs/novfs/novfs.c`)

The driver accesses the disk via callbacks, keeping it storage-agnostic:

```c
typedef int (*novfs_read_block_fn)(void *ctx, uint32_t blkno, void *buf);
typedef int (*novfs_write_block_fn)(void *ctx, uint32_t blkno, const void *buf);

sb_t *novfs_mount(novfs_read_block_fn  read_fn,
                  novfs_write_block_fn write_fn,
                  void *ctx);
```

Path: `novfs_lookup` scans a directory's data blocks comparing each dirent's
name. When found, `novfs_inode_from_disk` reads the disk inode and creates a
VFS inode. This is lazy: inode objects are created on demand (not cached
across lookups yet).

### mknovfs host tool

`tools/mknovfs/mknovfs.c` is compiled with the host GCC (not the
cross-compiler) and produces NovFS images for use as QEMU block devices:

```sh
make mknovfs
./build/mknovfs sysroot/ build/novfs.img 64
```

This creates a 64 MB image populated with the contents of `sysroot/`.

Options:
```
mknovfs <source-dir> <output-image> [size-mb]
  source-dir    Host directory tree to embed
  output-image  Raw binary output file
  size-mb       Image size in MB (default: 16, max: 2048)
```

The tool uses the same struct definitions as the kernel driver (copied
verbatim, with `__attribute__((packed))` instead of the kernel's `PACKED`
macro). Compile-time `static_assert` verifies that all struct sizes match.

---

## 9D — procfs

procfs has no backing storage. All content is generated at read time by
calling into live kernel subsystems.

### Virtual files

| Path | Content generator |
|------|-------------------|
| `/proc/meminfo` | PMM free/total pages |
| `/proc/scheduler` | MLFQ info + current thread |
| `/proc/<pid>/status` | PID, PPID, state, UID, GID, heap, signals |
| `/proc/<pid>/maps` | Address space ranges (stub) |

### On-read generation

```c
static ssize_t procfs_file_read(file_t *f, void *buf, size_t n) {
    char kbuf[4096];
    int len = gen_*(kbuf, sizeof(kbuf));   /* fills kbuf */

    if (f->pos >= (uint64_t)len) return 0; /* EOF */
    size_t avail = (size_t)(len - f->pos);
    size_t count = (n < avail) ? n : avail;
    memcpy(buf, kbuf + f->pos, count);
    f->pos += count;
    return (ssize_t)count;
}
```

Each `open` call clones the inode's `procfs_priv_t` into the `file_t` so
that multiple concurrent readers each have their own independent position.

### Dynamic directory listing

`procfs_root_readdir` enumerates the process table at readdir time:

```
pos 0 → "meminfo"
pos 1 → "scheduler"
pos 2 → PID of first live process
pos 3 → PID of second live process
...
```

Processes created or destroyed between two `readdir` calls will naturally
appear or disappear without any notification mechanism.

---

## How the pieces connect: open("/etc/passwd")

```
sys_open("/etc/passwd", O_RDONLY, 0)
  │
  ├─ copy_from_user(path, upath)
  │
  ├─ vfs_resolve("/etc/passwd")
  │     find mount point "/"  →  initrd superblock
  │     lookup "etc"          →  initrd directory inode
  │     lookup "passwd"       →  initrd file inode (points into CPIO data)
  │     return file inode
  │
  ├─ file_alloc()             →  file_t { inode, pos=0, flags }
  ├─ inode->fops->open(f, inode, flags)   [no-op for initrd]
  │
  └─ proc_alloc_fd(proc, file, flags)     →  fd = 3

sys_read(fd=3, ubuf, 128)
  │
  ├─ proc_get_file(proc, 3)
  ├─ vfs_read(file, kbuf, 128)
  │     file->ops->read(file, kbuf, 128)
  │       initrd_file_read → memcpy from CPIO data + advance pos
  │
  └─ copy_to_user(ubuf, kbuf, n)
```

---

## Exercises

### Beginner

1. Add `/proc/version` that outputs the `NOVOS_VERSION` and build date string.
2. Add `/proc/uptime` that outputs `g_pit_ticks / 1000` seconds.
3. Write a CPIO archive by hand (hex editor) with a single file `hello.txt`
   and verify it mounts correctly.

### Intermediate

4. Implement `sys_stat` (syscall 4). Call `vfs_resolve`, then fill in a
   `struct stat` from the `inode_t` fields and `copy_to_user` to user-space.
5. Implement `sys_getdents64` (syscall 217). Call `vfs_readdir` in a loop,
   convert `dirent_t` to `linux_dirent64`, and copy to user buffer.
6. Add NovFS single-indirect block support so files larger than 40 KB work.
   `get_data_block` already has the structure — fill in the indirect path.

### Advanced

7. Add an inode cache to NovFS. Currently every lookup allocates and discards
   inode objects. A simple array of `(ino → inode_t *)` with reference
   counting would avoid redundant block reads.
8. Implement `sys_mkdir` and `sys_creat` on top of NovFS. You will need to
   implement `inode_ops_t.create` and `inode_ops_t.mkdir`, allocate a new
   inode (bitmap bit-set), and add a dirent to the parent directory.
9. Implement `sys_mount` so user-space can mount a NovFS disk image (passed
   as a file path) at an arbitrary mount point.

---

## Milestone checklist

- [ ] `vfs_init()` runs without panic
- [ ] initrd mounts at `/`; `sys_open("/init")` returns a valid fd
- [ ] `sys_read` on an initrd file returns correct data
- [ ] procfs mounts at `/proc`; `sys_open("/proc/meminfo")` returns correct
      memory statistics
- [ ] `/proc/<pid>/status` shows correct PID and state for a live process
- [ ] `sys_open` on a non-existent path returns `-ENOENT`
- [ ] Two concurrent `sys_open` calls on the same file have independent positions
- [ ] `mknovfs` produces a valid NovFS image that `novfs_mount` accepts

---

## Further reading

- *The Design of the Unix Operating System* — Maurice Bach (chapter 5: Buffer
  Cache; chapter 4: Internal Representation of Files)
- Linux kernel documentation — `Documentation/filesystems/vfs.rst`
- *Understanding the Linux Kernel* — Bovet & Cesati (chapter 12: VFS)
- POSIX standard — `<sys/stat.h>`, `<dirent.h>`, `<fcntl.h>` definitions
- CPIO format specification — `man 5 cpio` (specifically the `newc` variant)
