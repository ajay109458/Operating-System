#ifndef _NOVOS_PIT_H_
#define _NOVOS_PIT_H_

#include "novos.h"

#define PIT_BASE_FREQ  1193182UL   /* PIT oscillator: 1.193182 MHz */

/* PIT I/O ports */
#define PIT_CHAN0      0x40        /* Channel 0 data (IRQ0) */
#define PIT_CHAN1      0x41        /* Channel 1 data        */
#define PIT_CHAN2      0x42        /* Channel 2 (PC speaker) */
#define PIT_CMD        0x43        /* Command/mode register  */

/* PIT command word bit fields */
#define PIT_CMD_CHAN0   0x00
#define PIT_CMD_ACCESS_LH 0x30    /* lobyte + hibyte */
#define PIT_CMD_MODE2   0x04      /* rate generator  */

void pit_init(uint32_t hz);

/* Tick counter — incremented by IRQ0 handler */
extern volatile uint64_t g_pit_ticks;

/* Milliseconds since boot (approximate) */
static inline uint64_t uptime_ms(void) {
    extern volatile uint32_t g_pit_hz;
    return g_pit_ticks * 1000 / g_pit_hz;
}

#endif /* _NOVOS_PIT_H_ */
