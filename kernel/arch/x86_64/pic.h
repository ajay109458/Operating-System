#ifndef _NOVOS_PIC_H_
#define _NOVOS_PIC_H_

#include "novos.h"

/* 8259 PIC ports */
#define PIC_MASTER_CMD   0x20
#define PIC_MASTER_DATA  0x21
#define PIC_SLAVE_CMD    0xA0
#define PIC_SLAVE_DATA   0xA1

/* PIC commands */
#define PIC_EOI          0x20    /* End-of-Interrupt */

/* IRQ numbers (pre-remapping hardware assignments) */
#define IRQ_TIMER        0    /* PIT channel 0     */
#define IRQ_KEYBOARD     1    /* PS/2 keyboard      */
#define IRQ_CASCADE      2    /* Slave PIC (internal) */
#define IRQ_COM2         3
#define IRQ_COM1         4
#define IRQ_LPT2         5
#define IRQ_FLOPPY       6
#define IRQ_LPT1         7
#define IRQ_RTC          8
#define IRQ_MOUSE        12   /* PS/2 mouse         */
#define IRQ_FPU          13
#define IRQ_ATA_PRIMARY  14
#define IRQ_ATA_SECONDARY 15

void pic_init(void);
void pic_send_eoi(uint8_t irq);
void pic_mask_irq(uint8_t irq);
void pic_unmask_irq(uint8_t irq);
bool pic_is_spurious(uint8_t irq);
uint16_t pic_get_isr(void);
uint16_t pic_get_irr(void);

#endif /* _NOVOS_PIC_H_ */
