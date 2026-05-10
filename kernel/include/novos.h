#ifndef _NOVOS_H_
#define _NOVOS_H_

/* NovOS — top-level types and constants used across the kernel.
 * Every kernel C file should include this header first. */

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>

/* ── Annotated address types ─────────────────────────────────────────────── */

typedef uint64_t paddr_t;          /* physical address */
typedef uint64_t vaddr_t;          /* virtual address  */
typedef uint64_t pte_t;            /* page table entry */

/* ── Kernel virtual address base ─────────────────────────────────────────── */

#define KERNEL_VIRT_BASE  UINT64_C(0xFFFFFFFF80000000)
#define KERNEL_PHYS_BASE  UINT64_C(0x0000000000100000)

#define PHYS_TO_VIRT(p)   ((vaddr_t)((p) + KERNEL_VIRT_BASE))
#define VIRT_TO_PHYS(v)   ((paddr_t)((v) - KERNEL_VIRT_BASE))

/* ── Compiler helpers ────────────────────────────────────────────────────── */

#define PACKED      __attribute__((packed))
#define ALIGNED(n)  __attribute__((aligned(n)))
#define NORETURN    __attribute__((noreturn))
#define ALWAYS_INLINE __attribute__((always_inline)) static inline
#define UNUSED      __attribute__((unused))
#define LIKELY(x)   __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)

/* ── Utility macros ──────────────────────────────────────────────────────── */

#define ARRAY_SIZE(arr)    (sizeof(arr) / sizeof((arr)[0]))
#define ALIGN_UP(x, a)     (((x) + (a) - 1) & ~((a) - 1))
#define ALIGN_DOWN(x, a)   ((x) & ~((a) - 1))
#define MIN(a, b)          ((a) < (b) ? (a) : (b))
#define MAX(a, b)          ((a) > (b) ? (a) : (b))
#define CLAMP(x, lo, hi)   MAX((lo), MIN((x), (hi)))

#define BIT(n)             (UINT64_C(1) << (n))
#define BIT_SET(x, n)      ((x) |=  BIT(n))
#define BIT_CLR(x, n)      ((x) &= ~BIT(n))
#define BIT_TEST(x, n)     (!!((x) & BIT(n)))

/* ── Paging constants ────────────────────────────────────────────────────── */

#define PAGE_SIZE     4096UL
#define PAGE_SHIFT    12
#define PAGE_MASK     (~(PAGE_SIZE - 1))

#define PAGE_ALIGN_UP(x)   ALIGN_UP((x),   PAGE_SIZE)
#define PAGE_ALIGN_DOWN(x) ALIGN_DOWN((x), PAGE_SIZE)

/* ── Kernel printk log levels ────────────────────────────────────────────── */

#define KERN_EMERG   "[EMERG] "
#define KERN_CRIT    "[CRIT]  "
#define KERN_ERR     "[ERR]   "
#define KERN_WARN    "[WARN]  "
#define KERN_INFO    "[INFO]  "
#define KERN_DEBUG   "[DEBUG] "

/* Forward declarations */
void printk(const char *fmt, ...);
void NORETURN kernel_panic(const char *fmt, ...);

/* ── Multiboot2 magic ────────────────────────────────────────────────────── */

#define MULTIBOOT2_MAGIC 0x36D76289U

#endif /* _NOVOS_H_ */
