/* NovOS Kernel Linker Script
 *
 * The kernel is linked at the higher half: -2GB (0xFFFFFFFF80000000).
 * During boot, Stage 2 identity-maps the first 4GB, so the physical load
 * address (1MB = 0x100000) and virtual address both resolve correctly until
 * the kernel sets up its own higher-half page tables.
 *
 * Section layout:
 *   .boot    — Multiboot2 header (must be in first 8KB of ELF)
 *   .text    — executable code
 *   .rodata  — read-only data (constants, string literals)
 *   .data    — initialized read/write data
 *   .bss     — zero-initialized data (not stored on disk)
 */

KERNEL_VIRT_BASE = 0xFFFFFFFF80000000;
KERNEL_PHYS_BASE = 0x0000000000100000;   /* 1MB */

OUTPUT_FORMAT("elf64-x86-64")
OUTPUT_ARCH(i386:x86-64)

ENTRY(kernel_entry)

SECTIONS
{
    . = KERNEL_VIRT_BASE + KERNEL_PHYS_BASE;

    /* ── Multiboot2 header — must appear within first 8192 bytes of the file */
    .boot : AT(ADDR(.boot) - KERNEL_VIRT_BASE)
    {
        KEEP(*(.multiboot2))
    }

    /* ── Executable code */
    .text : AT(ADDR(.text) - KERNEL_VIRT_BASE)
    {
        *(.text .text.*)
    }

    . = ALIGN(4096);

    /* ── Read-only data */
    .rodata : AT(ADDR(.rodata) - KERNEL_VIRT_BASE)
    {
        *(.rodata .rodata.*)
    }

    . = ALIGN(4096);

    /* ── Initialized data */
    .data : AT(ADDR(.data) - KERNEL_VIRT_BASE)
    {
        *(.data .data.*)
    }

    . = ALIGN(4096);

    /* ── Uninitialized data (zeroed at boot) */
    .bss : AT(ADDR(.bss) - KERNEL_VIRT_BASE)
    {
        __bss_start = .;
        *(.bss .bss.*)
        *(COMMON)
        __bss_end = .;
    }

    . = ALIGN(4096);
    __kernel_end = .;

    /* ── Discard C++ exception unwinding tables (not used in kernel) */
    /DISCARD/ :
    {
        *(.eh_frame)
        *(.note.GNU-stack)
        *(.comment)
    }
}
