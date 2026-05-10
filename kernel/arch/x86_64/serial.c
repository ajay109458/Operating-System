#include "arch/x86_64/serial.h"
#include "arch/x86_64/io.h"

/* UART 16550 register offsets from base port */
#define UART_THR   0   /* Transmitter Holding Register (write) */
#define UART_RBR   0   /* Receiver Buffer Register (read)       */
#define UART_DLL   0   /* Divisor Latch Low  (DLAB=1)           */
#define UART_DLH   1   /* Divisor Latch High (DLAB=1)           */
#define UART_IER   1   /* Interrupt Enable Register              */
#define UART_FCR   2   /* FIFO Control Register (write)         */
#define UART_LCR   3   /* Line Control Register                 */
#define UART_MCR   4   /* Modem Control Register                */
#define UART_LSR   5   /* Line Status Register                  */

#define UART_LCR_DLAB   0x80   /* Divisor Latch Access Bit */
#define UART_LCR_8N1    0x03   /* 8 data bits, no parity, 1 stop bit */
#define UART_LSR_THRE   0x20   /* Transmit Holding Register Empty */
#define UART_LSR_DR     0x01   /* Data Ready */
#define UART_MCR_DTR    0x01
#define UART_MCR_RTS    0x02

/* Base clock: 115200 baud divisor = 1 */
#define UART_DIVISOR(baud)  (115200 / (baud))

void serial_init(uint16_t port) {
    outb(port + UART_IER, 0x00);   /* disable all interrupts */

    /* Set baud rate divisor */
    outb(port + UART_LCR, UART_LCR_DLAB);
    outb(port + UART_DLL, UART_DIVISOR(SERIAL_BAUD) & 0xFF);
    outb(port + UART_DLH, UART_DIVISOR(SERIAL_BAUD) >> 8);

    /* 8N1: 8-bit, no parity, 1 stop bit */
    outb(port + UART_LCR, UART_LCR_8N1);

    /* Enable and reset FIFOs, 14-byte threshold */
    outb(port + UART_FCR, 0xC7);

    /* Bring DTR and RTS high */
    outb(port + UART_MCR, UART_MCR_DTR | UART_MCR_RTS);
}

static void uart_wait_tx(uint16_t port) {
    /* Spin until transmit holding register is empty */
    while (!(inb(port + UART_LSR) & UART_LSR_THRE))
        ;
}

void serial_putchar(uint16_t port, char c) {
    /* Translate bare \n to \r\n so terminals display correctly */
    if (c == '\n') {
        uart_wait_tx(port);
        outb(port + UART_THR, '\r');
    }
    uart_wait_tx(port);
    outb(port + UART_THR, (uint8_t)c);
}

void serial_puts(uint16_t port, const char *s) {
    while (*s) {
        serial_putchar(port, *s++);
    }
}

bool serial_rx_ready(uint16_t port) {
    return !!(inb(port + UART_LSR) & UART_LSR_DR);
}

char serial_getchar(uint16_t port) {
    while (!serial_rx_ready(port))
        ;
    return (char)inb(port + UART_RBR);
}

void serial1_putchar(char c) { serial_putchar(SERIAL_COM1, c); }
void serial1_puts(const char *s) { serial_puts(SERIAL_COM1, s); }
