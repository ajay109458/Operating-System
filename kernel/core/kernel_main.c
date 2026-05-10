#include "novos.h"
#include "core/printk.h"
#include "core/panic.h"
#include "core/multiboot2.h"
#include "core/string.h"
#include "arch/x86_64/vga.h"
#include "arch/x86_64/serial.h"
#include "arch/x86_64/idt.h"
#include "arch/x86_64/pic.h"
#include "arch/x86_64/pit.h"
#include "mm/pmm.h"
#include "mm/vmm.h"
#include "mm/kheap.h"
#include "sched/scheduler.h"
#include "proc/process.h"
#include "proc/signal.h"
#include "proc/ipc/pipe.h"
#include "proc/ipc/semaphore.h"
#include "proc/ipc/mutex.h"
#include "proc/ipc/condvar.h"
#include "syscall/syscall.h"
#include "fs/vfs.h"
#include "fs/initrd/initrd.h"
#include "fs/procfs/procfs.h"

#define NOVOS_VERSION "0.1.0"
#define NOVOS_CODENAME "Nova"

/* Print the boot banner to VGA and serial */
static void print_banner(void) {
    vga_set_color(VGA_ATTR(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK));
    printk("\n");
    printk("  ███╗   ██╗ ██████╗ ██╗   ██╗ ██████╗ ███████╗\n");
    printk("  ████╗  ██║██╔═══██╗██║   ██║██╔═══██╗██╔════╝\n");
    printk("  ██╔██╗ ██║██║   ██║██║   ██║██║   ██║███████╗\n");
    printk("  ██║╚██╗██║██║   ██║╚██╗ ██╔╝██║   ██║╚════██║\n");
    printk("  ██║ ╚████║╚██████╔╝ ╚████╔╝ ╚██████╔╝███████║\n");
    printk("  ╚═╝  ╚═══╝ ╚═════╝   ╚═══╝   ╚═════╝ ╚══════╝\n");
    printk("\n");
    vga_set_color(VGA_DEFAULT_ATTR);

    printk("  NovOS v%s \"%s\" — Educational Operating System\n",
           NOVOS_VERSION, NOVOS_CODENAME);
    printk("  Build: %s %s\n", __DATE__, __TIME__);
    printk("  https://github.com/novos-dev/novos\n\n");
    printk("─────────────────────────────────────────────────────────\n\n");
}

/* kernel_main: C entry point called by kernel_entry.asm
 *   magic — Multiboot2 magic (must be 0x36D76289)
 *   mbi   — physical pointer to Multiboot2 information structure */
void kernel_main(uint32_t magic, void *mbi) {
    /* ── Phase 3: Early output ─────────────────────────────────────────────── */
    vga_init();
    serial_init(SERIAL_COM1);

    print_banner();

    /* ── Phase 3: Multiboot2 ──────────────────────────────────────────────── */
    printk(KERN_INFO "Parsing Multiboot2 info...\n");
    mb2_parse(magic, mbi);
    mb2_print_mmap();

    if (g_mb2.cmdline) {
        printk(KERN_INFO "Cmdline: %s\n", g_mb2.cmdline);
    }

    /* ── Phase 5: Physical Memory Manager ─────────────────────────────────── */
    printk(KERN_INFO "Initializing physical memory manager...\n");
    pmm_init(&g_mb2);
    printk(KERN_INFO "PMM: %u MB usable physical memory.\n",
           (uint32_t)(pmm_free_pages() * PAGE_SIZE >> 20));

    /* ── Phase 5: Virtual Memory Manager ──────────────────────────────────── */
    printk(KERN_INFO "Initializing virtual memory manager...\n");
    vmm_init();

    /* ── Phase 5: Kernel heap ──────────────────────────────────────────────── */
    printk(KERN_INFO "Initializing kernel heap...\n");
    kheap_init();

    /* ── Phase 4: IDT + exceptions ────────────────────────────────────────── */
    printk(KERN_INFO "Installing IDT (256 vectors)...\n");
    idt_init();

    /* ── Phase 4: PIC ─────────────────────────────────────────────────────── */
    printk(KERN_INFO "Initializing 8259 PIC...\n");
    pic_init();

    /* ── Phase 4: PIT timer ───────────────────────────────────────────────── */
    printk(KERN_INFO "Configuring PIT at 1000 Hz...\n");
    pit_init(1000);

    /* Enable hardware interrupts */
    __asm__ volatile ("sti");
    printk(KERN_INFO "Interrupts enabled.\n");

    /* ── Phase 6: Scheduler ───────────────────────────────────────────────── */
    printk(KERN_INFO "Starting scheduler...\n");
    scheduler_init();

    /* ── Phase 7: Process subsystem ───────────────────────────────────────── */
    printk(KERN_INFO "Initializing process table...\n");
    proc_init();
    printk(KERN_INFO "Process table ready (%u slots).\n", PROC_MAX_PROCS);

    /* ── Phase 8: System calls ────────────────────────────────────────────── */
    printk(KERN_INFO "Enabling SYSCALL/SYSRET interface...\n");
    syscall_init();

    /* ── Phase 9A: VFS ────────────────────────────────────────────────────── */
    printk(KERN_INFO "Initializing VFS...\n");
    vfs_init();

    /* Mount initrd at "/" if provided as a Multiboot2 module */
    if (g_mb2.module_count > 0) {
        uint64_t mod_phys = g_mb2.modules[0].start;
        uint64_t mod_size = g_mb2.modules[0].end - mod_phys;
        /* Multiboot2 loads modules below 4 GB; they're identity-mapped. */
        const void *initrd_data = (const void *)(uintptr_t)mod_phys;
        printk(KERN_INFO "VFS: mounting initrd (%lu bytes) at '/'\n", mod_size);
        sb_t *initrd_sb = initrd_mount(initrd_data, (size_t)mod_size);
        if (initrd_sb) {
            vfs_mount("/", initrd_sb);
        } else {
            printk(KERN_WARN "VFS: initrd mount failed — no root filesystem.\n");
        }
    } else {
        printk(KERN_WARN "VFS: no initrd module found — '/' is empty.\n");
    }

    /* ── Phase 9D: procfs ─────────────────────────────────────────────────── */
    printk(KERN_INFO "Mounting procfs at '/proc'...\n");
    sb_t *pfs = procfs_mount();
    if (pfs) vfs_mount("/proc", pfs);

    /* Set up stdin/stdout/stderr for the kernel's "init" process context */
    if (g_current_proc) proc_setup_stdio(g_current_proc);

    /* ── Phase 7: IPC smoke test (pipes, semaphores, mutex, condvar) ─────── */
    {
        /* Pipe: write a string, read it back */
        pipe_t *p = pipe_create();
        ASSERT(p != NULL);
        const char *msg = "NovOS pipe OK";
        pipe_write(p, msg, strlen(msg));
        char rbuf[32] = {0};
        ssize_t n = pipe_read(p, rbuf, sizeof(rbuf) - 1);
        ASSERT(n == (ssize_t)strlen(msg));
        ASSERT(strcmp(rbuf, msg) == 0);
        pipe_unref(p);

        /* Semaphore: binary counting test */
        semaphore_t sem;
        sem_init(&sem, 1);
        ASSERT(sem_try_down(&sem));    /* count: 1 → 0 */
        ASSERT(!sem_try_down(&sem));   /* count: 0 → fail */
        sem_up(&sem);                  /* count: 0 → 1 */
        ASSERT(sem_try_down(&sem));    /* count: 1 → 0 */

        /* Mutex: lock/unlock idempotent in single-threaded boot context */
        mutex_t m;
        mutex_init(&m);
        ASSERT(mutex_try_lock(&m));
        mutex_unlock(&m);
        ASSERT(mutex_try_lock(&m));
        mutex_unlock(&m);

        printk(KERN_INFO "IPC primitives: pipe / semaphore / mutex OK.\n");
    }

    /* ── Milestone: Boot complete ─────────────────────────────────────────── */
    printk("\n");
    vga_set_color(VGA_ATTR(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK));
    printk("  [NOVOS_TEST_PASS] Boot sequence complete.\n");
    vga_set_color(VGA_DEFAULT_ATTR);
    printk("\n");
    printk("  NovOS is running.  Scheduler + Processes + IPC active.\n");
    printk("  Next: Phase 8 — System calls (SYSCALL/SYSRET).\n\n");

    /* Idle loop — scheduler takes over via PIT interrupts.
     * proc_signal_deliver() will be called on every return-from-kernel
     * once Phase 8 (syscall entry) is wired in. */
    for (;;) {
        __asm__ volatile ("hlt");
    }
}
