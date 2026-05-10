#ifndef _NOVOS_IDT_H_
#define _NOVOS_IDT_H_

#include "novos.h"

/* 64-bit IDT gate descriptor (16 bytes) */
typedef struct PACKED {
    uint16_t offset_low;     /* bits 0–15 of handler address  */
    uint16_t selector;       /* code segment selector          */
    uint8_t  ist;            /* Interrupt Stack Table index    */
    uint8_t  type_attr;      /* gate type + DPL + present bit  */
    uint16_t offset_mid;     /* bits 16–31 of handler address  */
    uint32_t offset_high;    /* bits 32–63 of handler address  */
    uint32_t reserved;
} idt_entry_t;

/* type_attr field: present(1) | DPL(2) | 0 | gate_type(4) */
#define IDT_PRESENT        0x80
#define IDT_DPL_KERNEL     0x00
#define IDT_DPL_USER       0x60
#define IDT_GATE_INTERRUPT 0x0E    /* clears IF on entry */
#define IDT_GATE_TRAP      0x0F    /* preserves IF on entry */

#define IDT_KERNEL_INT  (IDT_PRESENT | IDT_DPL_KERNEL | IDT_GATE_INTERRUPT)
#define IDT_KERNEL_TRAP (IDT_PRESENT | IDT_DPL_KERNEL | IDT_GATE_TRAP)
#define IDT_USER_INT    (IDT_PRESENT | IDT_DPL_USER   | IDT_GATE_INTERRUPT)

/* CPU-pushed interrupt frame (on kernel stack at interrupt entry) */
typedef struct PACKED {
    /* Saved by our stub (in order of pushes — reversed in memory) */
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    /* Pushed by stub (vector) and optionally by CPU (error code) */
    uint64_t vector;
    uint64_t error_code;
    /* Pushed automatically by CPU on interrupt */
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
} interrupt_frame_t;

/* IRQ base vector after PIC remapping (vectors 32–47) */
#define IRQ_BASE    32
#define IRQ(n)      (IRQ_BASE + (n))

/* Handler function pointer type */
typedef void (*irq_handler_t)(interrupt_frame_t *frame);

void idt_init(void);
void idt_set_gate(uint8_t vector, void *handler, uint8_t type_attr);
void idt_register_handler(uint8_t vector, irq_handler_t handler);

/* Exception vector numbers */
#define EXC_DE   0   /* Divide Error            */
#define EXC_DB   1   /* Debug                   */
#define EXC_NMI  2   /* Non-Maskable Interrupt  */
#define EXC_BP   3   /* Breakpoint              */
#define EXC_OF   4   /* Overflow                */
#define EXC_BR   5   /* BOUND Range Exceeded    */
#define EXC_UD   6   /* Undefined Opcode        */
#define EXC_NM   7   /* No Math Coprocessor     */
#define EXC_DF   8   /* Double Fault            */
#define EXC_TS  10   /* Invalid TSS             */
#define EXC_NP  11   /* Segment Not Present     */
#define EXC_SS  12   /* Stack Segment Fault     */
#define EXC_GP  13   /* General Protection      */
#define EXC_PF  14   /* Page Fault              */
#define EXC_MF  16   /* Math Fault              */
#define EXC_AC  17   /* Alignment Check         */
#define EXC_MC  18   /* Machine Check           */
#define EXC_XM  19   /* SIMD Floating-Point     */

#endif /* _NOVOS_IDT_H_ */
