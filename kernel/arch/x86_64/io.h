#ifndef _NOVOS_ARCH_IO_H_
#define _NOVOS_ARCH_IO_H_

/* x86_64 I/O port access via inline assembly.
 * In/out instructions are the only way to talk to legacy hardware
 * (PIC, PIT, UART, PS/2) that lives in the x86 I/O port address space. */

#include <stdint.h>

ALWAYS_INLINE uint8_t inb(uint16_t port) {
    uint8_t val;
    __asm__ volatile ("inb %1, %0" : "=a"(val) : "Nd"(port) : "memory");
    return val;
}

ALWAYS_INLINE uint16_t inw(uint16_t port) {
    uint16_t val;
    __asm__ volatile ("inw %1, %0" : "=a"(val) : "Nd"(port) : "memory");
    return val;
}

ALWAYS_INLINE uint32_t inl(uint16_t port) {
    uint32_t val;
    __asm__ volatile ("inl %1, %0" : "=a"(val) : "Nd"(port) : "memory");
    return val;
}

ALWAYS_INLINE void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" :: "a"(val), "Nd"(port) : "memory");
}

ALWAYS_INLINE void outw(uint16_t port, uint16_t val) {
    __asm__ volatile ("outw %0, %1" :: "a"(val), "Nd"(port) : "memory");
}

ALWAYS_INLINE void outl(uint16_t port, uint32_t val) {
    __asm__ volatile ("outl %0, %1" :: "a"(val), "Nd"(port) : "memory");
}

/* io_wait: brief I/O delay by writing to an unused port.
 * Required after some legacy hardware operations (PIC init). */
ALWAYS_INLINE void io_wait(void) {
    outb(0x80, 0);
}

/* cpuid: execute CPUID instruction */
ALWAYS_INLINE void cpuid(uint32_t leaf, uint32_t *eax, uint32_t *ebx,
                          uint32_t *ecx, uint32_t *edx) {
    __asm__ volatile ("cpuid"
        : "=a"(*eax), "=b"(*ebx), "=c"(*ecx), "=d"(*edx)
        : "a"(leaf)
        : "memory");
}

/* rdmsr / wrmsr: Model-Specific Register access */
ALWAYS_INLINE uint64_t rdmsr(uint32_t msr) {
    uint32_t lo, hi;
    __asm__ volatile ("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((uint64_t)hi << 32) | lo;
}

ALWAYS_INLINE void wrmsr(uint32_t msr, uint64_t val) {
    __asm__ volatile ("wrmsr"
        :: "c"(msr), "a"((uint32_t)val), "d"((uint32_t)(val >> 32)));
}

/* rdtsc: read timestamp counter (cycles since reset) */
ALWAYS_INLINE uint64_t rdtsc(void) {
    uint32_t lo, hi;
    __asm__ volatile ("rdtsc" : "=a"(lo), "=d"(hi) :: "memory");
    return ((uint64_t)hi << 32) | lo;
}

/* memory_barrier: prevent compiler/CPU reordering around device I/O */
ALWAYS_INLINE void memory_barrier(void) {
    __asm__ volatile ("mfence" ::: "memory");
}

#include "novos.h"

#endif /* _NOVOS_ARCH_IO_H_ */
