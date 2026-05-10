#include "arch/x86_64/idt.h"
#include "core/panic.h"
#include "core/printk.h"
#include "core/string.h"

#define IDT_ENTRIES 256
#define GDT_KERNEL_CODE_64 0x08

static idt_entry_t idt[IDT_ENTRIES] ALIGNED(16);
static irq_handler_t handlers[IDT_ENTRIES];

/* Stub address table defined in idt_stubs.asm */
extern uint64_t isr_stub_table[IDT_ENTRIES];

typedef struct PACKED {
    uint16_t limit;
    uint64_t base;
} idtr_t;

static void idt_encode_gate(idt_entry_t *e, uint64_t handler, uint8_t type_attr) {
    e->offset_low  = (uint16_t)(handler & 0xFFFF);
    e->selector    = GDT_KERNEL_CODE_64;
    e->ist         = 0;          /* use main interrupt stack */
    e->type_attr   = type_attr;
    e->offset_mid  = (uint16_t)((handler >> 16) & 0xFFFF);
    e->offset_high = (uint32_t)((handler >> 32) & 0xFFFFFFFF);
    e->reserved    = 0;
}

void idt_set_gate(uint8_t vector, void *handler, uint8_t type_attr) {
    idt_encode_gate(&idt[vector], (uint64_t)handler, type_attr);
}

void idt_register_handler(uint8_t vector, irq_handler_t handler) {
    handlers[vector] = handler;
}

void idt_init(void) {
    memset(idt,      0, sizeof(idt));
    memset(handlers, 0, sizeof(handlers));

    /* Install all 256 stubs */
    for (int i = 0; i < IDT_ENTRIES; i++) {
        idt_encode_gate(&idt[i], isr_stub_table[i], IDT_KERNEL_INT);
    }

    /* Traps (preserve IF): breakpoint and overflow can be triggered from user space */
    idt_encode_gate(&idt[EXC_BP], (void *)isr_stub_table[EXC_BP], IDT_USER_INT);
    idt_encode_gate(&idt[EXC_OF], (void *)isr_stub_table[EXC_OF], IDT_USER_INT);

    /* Load IDTR */
    static idtr_t idtr ALIGNED(8);
    idtr.limit = sizeof(idt) - 1;
    idtr.base  = (uint64_t)idt;
    __asm__ volatile ("lidt %0" :: "m"(idtr));
}

/* ── Exception name table ────────────────────────────────────────────────── */

static const char *exception_names[] = {
    [0]  = "#DE Divide Error",
    [1]  = "#DB Debug",
    [2]  = "NMI",
    [3]  = "#BP Breakpoint",
    [4]  = "#OF Overflow",
    [5]  = "#BR BOUND Range Exceeded",
    [6]  = "#UD Invalid Opcode",
    [7]  = "#NM No Math Coprocessor",
    [8]  = "#DF Double Fault",
    [10] = "#TS Invalid TSS",
    [11] = "#NP Segment Not Present",
    [12] = "#SS Stack Segment Fault",
    [13] = "#GP General Protection",
    [14] = "#PF Page Fault",
    [16] = "#MF Math Fault",
    [17] = "#AC Alignment Check",
    [18] = "#MC Machine Check",
    [19] = "#XM SIMD Floating-Point",
};

/* ── C-level interrupt dispatcher ────────────────────────────────────────── */

void interrupt_dispatch(interrupt_frame_t *frame) {
    uint64_t vec = frame->vector;

    /* Try registered handler first */
    if (handlers[vec]) {
        handlers[vec](frame);
        return;
    }

    /* Unhandled CPU exception → panic */
    if (vec < 32) {
        const char *name = (vec < ARRAY_SIZE(exception_names) && exception_names[vec])
                         ? exception_names[vec] : "Unknown Exception";

        printk(KERN_ERR "\nUnhandled exception %u: %s\n", (unsigned)vec, name);
        printk(KERN_ERR "  RIP=0x%016x  CS=0x%04x  RFLAGS=0x%016x\n",
               frame->rip, frame->cs, frame->rflags);
        printk(KERN_ERR "  RSP=0x%016x  SS=0x%04x\n", frame->rsp, frame->ss);

        if (vec == EXC_PF) {
            uint64_t cr2;
            __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
            printk(KERN_ERR "  Page fault address (CR2): 0x%016x\n", cr2);
            printk(KERN_ERR "  Error code: 0x%x (%s%s%s)\n",
                   frame->error_code,
                   (frame->error_code & 1) ? "protection-violation " : "not-present ",
                   (frame->error_code & 2) ? "write " : "read ",
                   (frame->error_code & 4) ? "user-mode" : "kernel-mode");
        }

        kernel_panic("Unhandled exception %u (%s) at RIP=0x%016x",
                     (unsigned)vec, name, frame->rip);
    }

    /* Unhandled IRQ — log and continue (spurious or unconfigured) */
    if (vec >= IRQ_BASE && vec < IRQ_BASE + 16) {
        printk(KERN_WARN "Unhandled IRQ%u (vector %u)\n",
               (unsigned)(vec - IRQ_BASE), (unsigned)vec);
    }
}
