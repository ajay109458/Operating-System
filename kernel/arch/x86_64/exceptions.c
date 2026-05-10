#include "arch/x86_64/idt.h"
#include "arch/x86_64/pic.h"
#include "core/panic.h"
#include "core/printk.h"

/* Individual exception handlers registered during idt_init().
 * Most simply delegate to the generic dispatcher in idt.c,
 * but critical ones (PF, GP, DF) get their own detailed handlers here. */

static void exc_divide_error(interrupt_frame_t *frame) {
    kernel_panic("#DE Divide Error at RIP=0x%016x", frame->rip);
}

static void exc_debug(interrupt_frame_t *frame) {
    printk(KERN_WARN "#DB Debug trap at RIP=0x%016x (continuing)\n", frame->rip);
}

static void exc_breakpoint(interrupt_frame_t *frame) {
    printk(KERN_INFO "#BP Breakpoint at RIP=0x%016x\n", frame->rip);
    printk(KERN_INFO "  Attach GDB or press any key to continue.\n");
    /* In a full implementation, wait for keyboard or GDB signal here */
}

static void exc_overflow(interrupt_frame_t *frame) {
    kernel_panic("#OF Overflow at RIP=0x%016x", frame->rip);
}

static void exc_invalid_opcode(interrupt_frame_t *frame) {
    kernel_panic("#UD Invalid Opcode at RIP=0x%016x", frame->rip);
}

static void exc_double_fault(interrupt_frame_t *frame) {
    /* Double fault is unrecoverable. The error code is always 0. */
    kernel_panic("#DF Double Fault! RSP=0x%016x", frame->rsp);
}

static void exc_general_protection(interrupt_frame_t *frame) {
    kernel_panic("#GP General Protection Fault\n"
                 "  RIP=0x%016x  CS=0x%04x  Error=0x%04x\n"
                 "  (segment selector in error code if nonzero)",
                 frame->rip, frame->cs, frame->error_code);
}

static void exc_page_fault(interrupt_frame_t *frame) {
    uint64_t cr2;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));

    uint64_t err = frame->error_code;
    bool present     = !!(err & (1 << 0));
    bool write       = !!(err & (1 << 1));
    bool user        = !!(err & (1 << 2));
    bool reserved    = !!(err & (1 << 3));
    bool instr_fetch = !!(err & (1 << 4));

    kernel_panic("#PF Page Fault\n"
                 "  Fault address: 0x%016x\n"
                 "  RIP:           0x%016x\n"
                 "  Cause: %s %s %s%s%s",
                 cr2, frame->rip,
                 present ? "protection-violation" : "not-present",
                 write ? "on-write" : "on-read",
                 user ? "user-mode" : "kernel-mode",
                 reserved ? " reserved-bits-set" : "",
                 instr_fetch ? " instruction-fetch" : "");
}

static void exc_alignment_check(interrupt_frame_t *frame) {
    kernel_panic("#AC Alignment Check at RIP=0x%016x  Error=0x%x",
                 frame->rip, frame->error_code);
}

static void exc_machine_check(interrupt_frame_t *frame) {
    (void)frame;
    kernel_panic("#MC Machine Check Exception — hardware error");
}

/* Register all exception-specific handlers */
void exceptions_init(void) {
    idt_register_handler(EXC_DE, exc_divide_error);
    idt_register_handler(EXC_DB, exc_debug);
    idt_register_handler(EXC_BP, exc_breakpoint);
    idt_register_handler(EXC_OF, exc_overflow);
    idt_register_handler(EXC_UD, exc_invalid_opcode);
    idt_register_handler(EXC_DF, exc_double_fault);
    idt_register_handler(EXC_GP, exc_general_protection);
    idt_register_handler(EXC_PF, exc_page_fault);
    idt_register_handler(EXC_AC, exc_alignment_check);
    idt_register_handler(EXC_MC, exc_machine_check);
}
