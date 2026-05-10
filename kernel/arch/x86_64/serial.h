#ifndef _NOVOS_SERIAL_H_
#define _NOVOS_SERIAL_H_

#include "novos.h"

#define SERIAL_COM1  0x3F8
#define SERIAL_COM2  0x2F8
#define SERIAL_BAUD  115200

void serial_init(uint16_t port);
void serial_putchar(uint16_t port, char c);
void serial_puts(uint16_t port, const char *s);
bool serial_rx_ready(uint16_t port);
char serial_getchar(uint16_t port);

/* Convenience wrappers that default to COM1 */
void serial1_putchar(char c);
void serial1_puts(const char *s);

#endif /* _NOVOS_SERIAL_H_ */
