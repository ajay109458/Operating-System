#include "arch/x86_64/pit.h"
#include "arch/x86_64/pic.h"
#include "arch/x86_64/idt.h"
#include "arch/x86_64/io.h"
#include "arch/x86_64/vga.h"
#include "core/printk.h"

volatile uint64_t g_pit_ticks = 0;
volatile uint32_t g_pit_hz    = 0;

static void pit_irq_handler(interrupt_frame_t *frame) {
    (void)frame;
    g_pit_ticks++;

    /* Display uptime counter in top-right corner of VGA (col 70, row 0) */
    static char uptimebuf[10];
    uint64_t secs = g_pit_ticks / g_pit_hz;
    uptimebuf[0] = '0' + (int)((secs / 10000) % 10);
    uptimebuf[1] = '0' + (int)((secs /  1000) % 10);
    uptimebuf[2] = '0' + (int)((secs /   100) % 10);
    uptimebuf[3] = '0' + (int)((secs /    10) % 10);
    uptimebuf[4] = '0' + (int)( secs          % 10);
    uptimebuf[5] = 's';
    uptimebuf[6] = '\0';

    uint8_t attr = VGA_ATTR(VGA_COLOR_DARK_GREY, VGA_COLOR_BLACK);
    for (int i = 0; uptimebuf[i]; i++) {
        vga_write_at(0, 74 + i, uptimebuf[i], attr);
    }

    /* Notify scheduler of a tick (defined in sched/scheduler.c) */
    extern void scheduler_tick(void);
    scheduler_tick();

    pic_send_eoi(IRQ_TIMER);
}

void pit_init(uint32_t hz) {
    g_pit_hz = hz;

    uint32_t divisor = PIT_BASE_FREQ / hz;
    if (divisor > 0xFFFF) divisor = 0xFFFF;
    if (divisor < 1)      divisor = 1;

    /* Configure PIT channel 0: rate generator, lobyte+hibyte */
    outb(PIT_CMD,   PIT_CMD_CHAN0 | PIT_CMD_ACCESS_LH | PIT_CMD_MODE2);
    outb(PIT_CHAN0, (uint8_t)(divisor & 0xFF));
    outb(PIT_CHAN0, (uint8_t)(divisor >> 8));

    /* Register IRQ0 handler and unmask the timer */
    idt_register_handler(IRQ(IRQ_TIMER), pit_irq_handler);
    pic_unmask_irq(IRQ_TIMER);

    printk(KERN_DEBUG "PIT: %u Hz (divisor=%u)\n", hz, divisor);
}
