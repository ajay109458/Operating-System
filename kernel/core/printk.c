#include "core/printk.h"
#include "core/string.h"
#include "arch/x86_64/vga.h"
#include "arch/x86_64/serial.h"

/* printk: kernel printf — writes to VGA text buffer AND serial COM1.
 * Serial output survives reboots (captured by QEMU -serial stdio).
 * Call from any context where interrupts are safe. */

static int current_loglevel = LOGLEVEL_DEBUG;

void printk_set_loglevel(int level) {
    current_loglevel = level;
}

static void emit_char(char c) {
    vga_putchar(c);
    serial1_putchar(c);
}

static void emit_str(const char *s) {
    while (*s) emit_char(*s++);
}

void vprintk(const char *fmt, va_list ap) {
    char buf[512];
    vsnprintf(buf, sizeof(buf), fmt, ap);
    emit_str(buf);
}

void printk(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprintk(fmt, ap);
    va_end(ap);
}
