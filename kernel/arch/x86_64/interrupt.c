#include "arch/x86_64/idt.h"
#include "arch/x86_64/pic.h"
#include "core/printk.h"

/* interrupt.c — IRQ-level driver registration and keyboard stub.
 * Device drivers call idt_register_handler() to install their handlers. */

/* PS/2 keyboard: accumulate scan codes and print ASCII (basic, no full keymap) */
static const char scancode_to_ascii[] = {
    0,   0,  '1','2','3','4','5','6','7','8','9','0','-','=', 0,  '\t',
    'q','w','e','r','t','y','u','i','o','p','[',']','\n', 0, 'a','s',
    'd','f','g','h','j','k','l',';','\'','`', 0, '\\','z','x','c','v',
    'b','n','m',',','.','/', 0, '*', 0, ' '
};

static void keyboard_handler(interrupt_frame_t *frame) {
    (void)frame;
    extern uint8_t inb(uint16_t);  /* forward from io.h (already included via novos.h) */

    uint8_t scancode = inb(0x60);   /* read PS/2 scan code */

    /* Only handle key-down events (bit 7 = 0) */
    if (!(scancode & 0x80)) {
        if (scancode < sizeof(scancode_to_ascii) && scancode_to_ascii[scancode]) {
            /* In a real kernel this would go to a TTY buffer.
             * For Phase 4, just echo directly to VGA. */
            extern void vga_putchar(char);
            vga_putchar(scancode_to_ascii[scancode]);
        }
    }

    pic_send_eoi(IRQ_KEYBOARD);
}

/* Called from idt_init() to wire up device-level handlers */
void interrupts_init_devices(void) {
    idt_register_handler(IRQ(IRQ_KEYBOARD), keyboard_handler);
    pic_unmask_irq(IRQ_KEYBOARD);
    printk(KERN_DEBUG "Keyboard IRQ1 handler installed.\n");
}
