#include "core/panic.h"
#include "core/printk.h"
#include "arch/x86_64/vga.h"

/* Inline assembly to read CPU registers into a struct for the dump */
typedef struct {
    uint64_t rax, rbx, rcx, rdx;
    uint64_t rsi, rdi, rbp, rsp;
    uint64_t r8,  r9,  r10, r11;
    uint64_t r12, r13, r14, r15;
    uint64_t rip, rflags;
    uint64_t cr0, cr2, cr3, cr4;
} regs_snapshot_t;

static void snapshot_registers(regs_snapshot_t *r) {
    __asm__ volatile (
        "mov %%rax, %0\n"  "mov %%rbx, %1\n"  "mov %%rcx, %2\n"  "mov %%rdx, %3\n"
        "mov %%rsi, %4\n"  "mov %%rdi, %5\n"  "mov %%rbp, %6\n"  "mov %%rsp, %7\n"
        "mov %%r8,  %8\n"  "mov %%r9,  %9\n"  "mov %%r10, %10\n" "mov %%r11, %11\n"
        "mov %%r12, %12\n" "mov %%r13, %13\n" "mov %%r14, %14\n" "mov %%r15, %15\n"
        : "=m"(r->rax), "=m"(r->rbx), "=m"(r->rcx), "=m"(r->rdx),
          "=m"(r->rsi), "=m"(r->rdi), "=m"(r->rbp), "=m"(r->rsp),
          "=m"(r->r8),  "=m"(r->r9),  "=m"(r->r10), "=m"(r->r11),
          "=m"(r->r12), "=m"(r->r13), "=m"(r->r14), "=m"(r->r15)
        :: "memory"
    );
    __asm__ volatile ("lea (%%rip), %0" : "=r"(r->rip));
    __asm__ volatile ("pushfq; pop %0"  : "=r"(r->rflags));
    __asm__ volatile ("mov %%cr0, %0"   : "=r"(r->cr0));
    __asm__ volatile ("mov %%cr2, %0"   : "=r"(r->cr2));
    __asm__ volatile ("mov %%cr3, %0"   : "=r"(r->cr3));
    __asm__ volatile ("mov %%cr4, %0"   : "=r"(r->cr4));
}

void dump_registers(void) {
    regs_snapshot_t r;
    snapshot_registers(&r);

    printk("\n── Register Dump ──────────────────────────────────────\n");
    printk("  RAX=%016x  RBX=%016x\n", r.rax, r.rbx);
    printk("  RCX=%016x  RDX=%016x\n", r.rcx, r.rdx);
    printk("  RSI=%016x  RDI=%016x\n", r.rsi, r.rdi);
    printk("  RSP=%016x  RBP=%016x\n", r.rsp, r.rbp);
    printk("  R8 =%016x  R9 =%016x\n", r.r8,  r.r9);
    printk("  R10=%016x  R11=%016x\n", r.r10, r.r11);
    printk("  R12=%016x  R13=%016x\n", r.r12, r.r13);
    printk("  R14=%016x  R15=%016x\n", r.r14, r.r15);
    printk("  RIP=%016x  RFLAGS=%016x\n", r.rip, r.rflags);
    printk("  CR0=%016x  CR2=%016x\n", r.cr0, r.cr2);
    printk("  CR3=%016x  CR4=%016x\n", r.cr3, r.cr4);
    printk("───────────────────────────────────────────────────────\n");
}

NORETURN void kernel_panic(const char *fmt, ...) {
    /* Disable interrupts immediately — no more preemption */
    __asm__ volatile ("cli");

    /* Paint the screen red (BSOD style) */
    vga_set_color(VGA_PANIC_ATTR);
    vga_clear();

    printk("\n");
    printk("  ╔══════════════════════════════════════════════════╗\n");
    printk("  ║           N O V O S   K E R N E L  P A N I C    ║\n");
    printk("  ╚══════════════════════════════════════════════════╝\n\n");

    va_list ap;
    va_start(ap, fmt);
    printk("  Reason: ");
    vprintk(fmt, ap);
    va_end(ap);
    printk("\n\n");

    dump_registers();

    printk("\n  System halted. Attach GDB or reboot.\n");
    printk("  (QEMU: Ctrl+A X to exit)\n");

    /* Halt forever */
    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}
