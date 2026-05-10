#include "fs/procfs/procfs.h"
#include "fs/vfs.h"
#include "proc/process.h"
#include "mm/pmm.h"
#include "sched/scheduler.h"
#include "mm/kheap.h"
#include "core/string.h"
#include "core/printk.h"

/* ── procfs design ───────────────────────────────────────────────────────── *
 *
 * procfs has no on-disk state.  All content is generated at read time by
 * calling into kernel subsystems.  There are two kinds of files:
 *
 *   PROCFS_ROOT_FILE  — files directly under /proc/ (meminfo, scheduler)
 *   PROCFS_PID_FILE   — files under /proc/<pid>/   (status, maps)
 *
 * Content is generated into a single 4 KB kernel buffer.  For larger
 * content a streaming approach (Phase 10 extension) would be needed.
 */

#define PROCFS_BUF_SIZE  4096

/* ── Content generators ──────────────────────────────────────────────────── */

static int gen_meminfo(char *buf, size_t sz) {
    uint64_t free_pages  = pmm_free_pages();
    uint64_t total_pages = pmm_total_pages();
    return snprintf(buf, sz,
        "MemTotal:     %8lu kB\n"
        "MemFree:      %8lu kB\n"
        "MemUsed:      %8lu kB\n",
        total_pages * (PAGE_SIZE / 1024),
        free_pages  * (PAGE_SIZE / 1024),
        (total_pages - free_pages) * (PAGE_SIZE / 1024));
}

static int gen_scheduler(char *buf, size_t sz) {
    int n = snprintf(buf, sz, "Scheduler: MLFQ (4 levels)\n");
    if (g_current_thread) {
        n += snprintf(buf + n, sz - (size_t)n,
            "Running:   TID=%lu '%s' (level=%d used=%u ticks)\n",
            g_current_thread->tid,
            g_current_thread->name,
            g_current_thread->mlfq_level,
            g_current_thread->time_used);
    }
    return n;
}

static int gen_proc_status(uint32_t pid, char *buf, size_t sz) {
    process_t *proc = proc_find(pid);
    if (!proc) return -2;   /* -ENOENT */

    static const char *state_names[] = {
        [PROC_RUNNING]  = "running",
        [PROC_SLEEPING] = "sleeping",
        [PROC_STOPPED]  = "stopped",
        [PROC_ZOMBIE]   = "zombie",
        [PROC_DEAD]     = "dead",
    };
    const char *st = (proc->state < 5) ? state_names[proc->state] : "unknown";

    return snprintf(buf, sz,
        "Name:   %s\n"
        "State:  %s\n"
        "Pid:    %u\n"
        "PPid:   %u\n"
        "Uid:    %u\n"
        "Gid:    %u\n"
        "VmBrk:  %lu kB\n"
        "SigPnd: %08x\n"
        "SigBlk: %08x\n",
        proc->name, st,
        proc->pid, proc->ppid,
        proc->uid, proc->gid,
        (proc->brk - proc->brk_start) / 1024,
        proc->sig_pending,
        proc->sig_blocked);
}

static int gen_proc_maps(uint32_t pid, char *buf, size_t sz) {
    process_t *proc = proc_find(pid);
    if (!proc) return -2;
    return snprintf(buf, sz,
        "00000000-0fffffff r--p  [text]\n"
        "%016lx-%016lx rw-p  [heap]\n"
        "00007fffff800000-00007fffffffffff rw-p  [stack]\n",
        proc->brk_start, proc->brk);
}

/* ── procfs inode private data ───────────────────────────────────────────── */

typedef enum {
    PNODE_ROOT,          /* /proc/              (directory) */
    PNODE_PID_DIR,       /* /proc/<pid>/        (directory) */
    PNODE_MEMINFO,       /* /proc/meminfo       (regular file) */
    PNODE_SCHEDULER,     /* /proc/scheduler     (regular file) */
    PNODE_PID_STATUS,    /* /proc/<pid>/status  (regular file) */
    PNODE_PID_MAPS,      /* /proc/<pid>/maps    (regular file) */
} pnode_type_t;

typedef struct {
    pnode_type_t type;
    uint32_t     pid;    /* for PID-specific nodes */
} procfs_priv_t;

/* ── File ops ─────────────────────────────────────────────────────────────── */

static ssize_t procfs_file_read(file_t *f, void *buf, size_t n) {
    procfs_priv_t *priv = (procfs_priv_t *)f->private;
    if (!priv) return -9;

    /* Generate content on first read (pos == 0) or re-read */
    char kbuf[PROCFS_BUF_SIZE];
    int len = 0;

    switch (priv->type) {
        case PNODE_MEMINFO:
            len = gen_meminfo(kbuf, sizeof(kbuf));
            break;
        case PNODE_SCHEDULER:
            len = gen_scheduler(kbuf, sizeof(kbuf));
            break;
        case PNODE_PID_STATUS:
            len = gen_proc_status(priv->pid, kbuf, sizeof(kbuf));
            break;
        case PNODE_PID_MAPS:
            len = gen_proc_maps(priv->pid, kbuf, sizeof(kbuf));
            break;
        default:
            return -22;
    }

    if (len < 0) return (ssize_t)len;

    if (f->pos >= (uint64_t)len) return 0;   /* EOF */
    size_t avail = (size_t)(len - (int)f->pos);
    size_t count = (n < avail) ? n : avail;
    memcpy(buf, kbuf + f->pos, count);
    f->pos += count;
    return (ssize_t)count;
}

static void procfs_file_close(file_t *f) {
    if (f->private) { kfree(f->private); f->private = NULL; }
}

static int procfs_file_open(file_t *f, inode_t *inode, int flags) {
    (void)flags;
    /* Clone the priv so each open file has its own pos state */
    procfs_priv_t *src  = (procfs_priv_t *)inode->private;
    procfs_priv_t *copy = kzalloc(sizeof(procfs_priv_t));
    if (!copy) return -12;
    *copy = *src;
    f->private = copy;
    return 0;
}

static const file_ops_t procfs_file_fops = {
    .open  = procfs_file_open,
    .close = procfs_file_close,
    .read  = procfs_file_read,
};

/* ── Directory readdir for /proc/ root ───────────────────────────────────── */

static int procfs_root_readdir(file_t *f, dirent_t *out) {
    /* Entries: meminfo (0), scheduler (1), then one dir per live process */
    uint64_t pos = f->pos;

    if (pos == 0) {
        out->ino = 2; out->type = DT_REG;
        strcpy(out->name, "meminfo");
        f->pos++; return 1;
    }
    if (pos == 1) {
        out->ino = 3; out->type = DT_REG;
        strcpy(out->name, "scheduler");
        f->pos++; return 1;
    }

    /* Walk process table for live processes */
    uint64_t pidx = pos - 2;
    uint64_t found = 0;
    for (uint32_t p = 1; p < PROC_MAX_PROCS; p++) {
        if (!g_process_table[p]) continue;
        if (g_process_table[p]->state == PROC_DEAD) continue;
        if (found == pidx) {
            out->ino  = 0x8000 + p;
            out->type = DT_DIR;
            snprintf(out->name, VFS_NAME_MAX, "%u", p);
            f->pos++;
            return 1;
        }
        found++;
    }
    return 0;   /* end */
}

static const file_ops_t procfs_root_dir_fops = {
    .readdir = procfs_root_readdir,
};

/* ── Inode ops for /proc/ root ───────────────────────────────────────────── */

static sb_t *g_procfs_sb = NULL;

static inode_t *make_file_inode(pnode_type_t type, uint32_t pid) {
    inode_t *inode = inode_alloc(g_procfs_sb);
    if (!inode) return NULL;
    inode->mode    = S_IFREG | 0444;
    inode->ino     = (uint64_t)type * 1000 + pid;
    inode->fops    = &procfs_file_fops;

    procfs_priv_t *priv = kzalloc(sizeof(procfs_priv_t));
    if (!priv) { kfree(inode); return NULL; }
    priv->type = type;
    priv->pid  = pid;
    inode->private = priv;
    return inode;
}

static inode_t *make_pid_dir(uint32_t pid, inode_t *parent);

static inode_t *procfs_root_lookup(inode_t *dir, const char *name) {
    (void)dir;

    if (strcmp(name, "meminfo") == 0)   return make_file_inode(PNODE_MEMINFO, 0);
    if (strcmp(name, "scheduler") == 0) return make_file_inode(PNODE_SCHEDULER, 0);

    /* Try numeric PID */
    uint32_t pid = 0;
    for (const char *p = name; *p; p++) {
        if (*p < '0' || *p > '9') return NULL;
        pid = pid * 10 + (uint32_t)(*p - '0');
    }
    if (!pid || pid >= PROC_MAX_PROCS) return NULL;
    if (!g_process_table[pid] || g_process_table[pid]->state == PROC_DEAD)
        return NULL;
    return make_pid_dir(pid, dir);
}

static const inode_ops_t procfs_root_iops = {
    .lookup  = procfs_root_lookup,
    /* readdir implemented via file ops */
};

/* ── Per-PID directory ───────────────────────────────────────────────────── */

static int procfs_pid_readdir(file_t *f, dirent_t *out) {
    procfs_priv_t *priv = (procfs_priv_t *)f->private;
    uint32_t pid = priv->pid;

    struct { const char *name; pnode_type_t type; } entries[] = {
        { "status", PNODE_PID_STATUS },
        { "maps",   PNODE_PID_MAPS   },
    };
    uint64_t nentries = 2;

    if (f->pos >= nentries) return 0;
    out->ino  = (uint64_t)entries[f->pos].type * 1000 + pid;
    out->type = DT_REG;
    strcpy(out->name, entries[f->pos].name);
    f->pos++;
    return 1;
}

static int procfs_pid_dir_open(file_t *f, inode_t *inode, int flags) {
    (void)flags;
    procfs_priv_t *src  = (procfs_priv_t *)inode->private;
    procfs_priv_t *copy = kzalloc(sizeof(procfs_priv_t));
    if (!copy) return -12;
    *copy = *src;
    f->private = copy;
    return 0;
}

static void procfs_pid_dir_close(file_t *f) {
    if (f->private) { kfree(f->private); f->private = NULL; }
}

static const file_ops_t procfs_pid_dir_fops = {
    .open    = procfs_pid_dir_open,
    .close   = procfs_pid_dir_close,
    .readdir = procfs_pid_readdir,
};

static inode_t *procfs_pid_lookup(inode_t *dir, const char *name) {
    procfs_priv_t *priv = (procfs_priv_t *)dir->private;
    uint32_t pid = priv->pid;

    if (strcmp(name, "status") == 0) return make_file_inode(PNODE_PID_STATUS, pid);
    if (strcmp(name, "maps")   == 0) return make_file_inode(PNODE_PID_MAPS,   pid);
    return NULL;
}

static const inode_ops_t procfs_pid_dir_iops = {
    .lookup = procfs_pid_lookup,
};

static inode_t *make_pid_dir(uint32_t pid, inode_t *parent) {
    inode_t *dir = inode_alloc(g_procfs_sb);
    if (!dir) return NULL;
    dir->mode   = S_IFDIR | 0555;
    dir->ino    = 0x8000 + pid;
    dir->parent = parent;
    dir->ops    = &procfs_pid_dir_iops;
    dir->fops   = &procfs_pid_dir_fops;

    procfs_priv_t *priv = kzalloc(sizeof(procfs_priv_t));
    if (!priv) { kfree(dir); return NULL; }
    priv->type = PNODE_PID_DIR;
    priv->pid  = pid;
    dir->private = priv;
    return dir;
}

/* ── procfs_mount ────────────────────────────────────────────────────────── */

sb_t *procfs_mount(void) {
    sb_t *sb = kzalloc(sizeof(sb_t));
    if (!sb) return NULL;
    g_procfs_sb = sb;

    inode_t *root = inode_alloc(sb);
    if (!root) { kfree(sb); return NULL; }
    root->mode   = S_IFDIR | 0555;
    root->ino    = 1;
    root->parent = NULL;
    root->ops    = &procfs_root_iops;
    root->fops   = &procfs_root_dir_fops;

    procfs_priv_t *priv = kzalloc(sizeof(procfs_priv_t));
    if (!priv) { kfree(root); kfree(sb); return NULL; }
    priv->type = PNODE_ROOT;
    root->private = priv;

    sb->root = root;
    printk(KERN_INFO "procfs: mounted virtual /proc filesystem.\n");
    return sb;
}
