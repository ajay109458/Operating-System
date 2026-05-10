#ifndef _NOVOS_PANIC_H_
#define _NOVOS_PANIC_H_

#include "novos.h"

/* kernel_panic: print a message, dump registers, and halt forever.
 * Never returns. Call when the kernel encounters an unrecoverable error. */
void NORETURN kernel_panic(const char *fmt, ...);

/* dump_registers: print all general-purpose and control registers.
 * Called automatically by kernel_panic and exception handlers. */
void dump_registers(void);

/* PANIC macro with file/line info auto-injected */
#define PANIC(fmt, ...) \
    kernel_panic("[%s:%d] " fmt, __FILE__, __LINE__, ##__VA_ARGS__)

/* ASSERT: panic if condition is false */
#define ASSERT(cond) \
    do { \
        if (UNLIKELY(!(cond))) \
            PANIC("Assertion failed: " #cond); \
    } while (0)

#define ASSERT_EQ(a, b) \
    do { \
        if (UNLIKELY((a) != (b))) \
            PANIC("Assertion failed: " #a " (%lu) != " #b " (%lu)", \
                  (unsigned long)(a), (unsigned long)(b)); \
    } while (0)

#endif /* _NOVOS_PANIC_H_ */
