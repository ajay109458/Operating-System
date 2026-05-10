#include "arch/x86_64/pic.h"
#include "arch/x86_64/io.h"
#include "arch/x86_64/idt.h"

/* Remap IRQ0-7 to vectors 32-39, IRQ8-15 to vectors 40-47.
 * Without remapping they collide with CPU exception vectors 8-15. */
#define PIC_MASTER_OFFSET  IRQ_BASE        /* 32 */
#define PIC_SLAVE_OFFSET   (IRQ_BASE + 8)  /* 40 */

/* Initialization Command Words */
#define ICW1_INIT   0x10
#define ICW1_ICW4   0x01
#define ICW4_8086   0x01

void pic_init(void) {
    /* Save current masks */
    uint8_t mask_master = inb(PIC_MASTER_DATA);
    uint8_t mask_slave  = inb(PIC_SLAVE_DATA);

    /* Start initialization sequence (cascade mode) */
    outb(PIC_MASTER_CMD, ICW1_INIT | ICW1_ICW4);
    io_wait();
    outb(PIC_SLAVE_CMD,  ICW1_INIT | ICW1_ICW4);
    io_wait();

    /* ICW2: vector offsets */
    outb(PIC_MASTER_DATA, PIC_MASTER_OFFSET);
    io_wait();
    outb(PIC_SLAVE_DATA,  PIC_SLAVE_OFFSET);
    io_wait();

    /* ICW3: cascade wiring (master tells slave it's at IRQ2; slave tells master its ID) */
    outb(PIC_MASTER_DATA, 0x04);    /* slave at IRQ2 = bit 2 */
    io_wait();
    outb(PIC_SLAVE_DATA, 0x02);     /* slave ID = 2 */
    io_wait();

    /* ICW4: 8086 mode */
    outb(PIC_MASTER_DATA, ICW4_8086);
    io_wait();
    outb(PIC_SLAVE_DATA,  ICW4_8086);
    io_wait();

    /* Restore masks — mask everything except timer and keyboard initially */
    outb(PIC_MASTER_DATA, mask_master & ~((1 << IRQ_TIMER) | (1 << IRQ_KEYBOARD)));
    outb(PIC_SLAVE_DATA,  0xFF);    /* mask all slave IRQs initially */
}

void pic_send_eoi(uint8_t irq) {
    /* Slave PIC needs EOI if IRQ came from the slave (IRQ 8–15) */
    if (irq >= 8) {
        outb(PIC_SLAVE_CMD, PIC_EOI);
    }
    outb(PIC_MASTER_CMD, PIC_EOI);
}

void pic_mask_irq(uint8_t irq) {
    uint16_t port = (irq < 8) ? PIC_MASTER_DATA : PIC_SLAVE_DATA;
    uint8_t  bit  = (irq < 8) ? irq : (irq - 8);
    outb(port, inb(port) | (1 << bit));
}

void pic_unmask_irq(uint8_t irq) {
    uint16_t port = (irq < 8) ? PIC_MASTER_DATA : PIC_SLAVE_DATA;
    uint8_t  bit  = (irq < 8) ? irq : (irq - 8);
    outb(port, inb(port) & ~(1 << bit));
}

/* Read In-Service Register (ISR) — bitmask of IRQs currently being serviced */
uint16_t pic_get_isr(void) {
    outb(PIC_MASTER_CMD, 0x0B);
    outb(PIC_SLAVE_CMD,  0x0B);
    return ((uint16_t)inb(PIC_SLAVE_CMD) << 8) | inb(PIC_MASTER_CMD);
}

/* Read Interrupt Request Register (IRR) — pending IRQs */
uint16_t pic_get_irr(void) {
    outb(PIC_MASTER_CMD, 0x0A);
    outb(PIC_SLAVE_CMD,  0x0A);
    return ((uint16_t)inb(PIC_SLAVE_CMD) << 8) | inb(PIC_MASTER_CMD);
}

/* Detect spurious IRQ7/IRQ15 — check ISR before handling */
bool pic_is_spurious(uint8_t irq) {
    if (irq == 7 || irq == 15) {
        uint16_t isr = pic_get_isr();
        uint16_t bit = (irq == 7) ? (1 << 7) : (1 << 15);
        return !(isr & bit);
    }
    return false;
}
