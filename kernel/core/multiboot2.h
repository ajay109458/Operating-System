#ifndef _NOVOS_MULTIBOOT2_H_
#define _NOVOS_MULTIBOOT2_H_

#include "novos.h"

/* Multiboot2 specification tag types */
#define MB2_TAG_END           0
#define MB2_TAG_CMDLINE       1
#define MB2_TAG_BOOTLOADER    2
#define MB2_TAG_MODULE        3
#define MB2_TAG_MMAP          6
#define MB2_TAG_FRAMEBUFFER   8
#define MB2_TAG_ACPI_OLD      14
#define MB2_TAG_ACPI_NEW      15
#define MB2_TAG_NETWORK       16
#define MB2_TAG_EFI_MMAP      17

/* Memory map entry types */
#define MB2_MMAP_AVAILABLE    1
#define MB2_MMAP_RESERVED     2
#define MB2_MMAP_ACPI_RECLAM  3
#define MB2_MMAP_ACPI_NVS     4
#define MB2_MMAP_BAD_RAM      5

typedef struct PACKED {
    uint32_t total_size;
    uint32_t reserved;
} mb2_info_t;

typedef struct PACKED {
    uint32_t type;
    uint32_t size;
} mb2_tag_t;

typedef struct PACKED {
    uint32_t type;
    uint32_t size;
    uint32_t entry_size;
    uint32_t entry_version;
    /* followed by (size - 16) bytes of entries */
} mb2_tag_mmap_t;

typedef struct PACKED {
    uint64_t base_addr;
    uint64_t length;
    uint32_t type;
    uint32_t reserved;
} mb2_mmap_entry_t;

typedef struct PACKED {
    uint32_t type;
    uint32_t size;
    uint32_t mod_start;
    uint32_t mod_end;
    /* followed by NUL-terminated string */
} mb2_tag_module_t;

typedef struct PACKED {
    uint32_t type;
    uint32_t size;
    uint64_t fb_addr;
    uint32_t fb_pitch;
    uint32_t fb_width;
    uint32_t fb_height;
    uint8_t  fb_bpp;
    uint8_t  fb_type;
    uint16_t reserved;
} mb2_tag_framebuffer_t;

/* Parsed result of the memory map — filled by mb2_parse() */
#define MB2_MMAP_MAX_ENTRIES 64

typedef struct {
    uint64_t base;
    uint64_t length;
    uint32_t type;
} mmap_region_t;

/* Parsed initrd module from Multiboot2 tag type 3 */
typedef struct {
    uint64_t   start;    /* physical address of module data */
    uint64_t   end;      /* physical address past end of module */
    const char *cmdline; /* module command-line string */
} mb2_module_t;

#define MB2_MAX_MODULES  4

typedef struct {
    uint32_t      count;
    mmap_region_t regions[MB2_MMAP_MAX_ENTRIES];
    uint64_t      total_bytes;
    uint64_t      usable_bytes;
    const char   *cmdline;
    uint64_t      fb_addr;
    uint32_t      fb_width, fb_height, fb_pitch;
    uint8_t       fb_bpp;
    /* Modules (e.g., initrd) */
    mb2_module_t  modules[MB2_MAX_MODULES];
    uint32_t      module_count;
} mb2_parsed_t;

extern mb2_parsed_t g_mb2;

void mb2_parse(uint32_t magic, void *mbi_phys);
void mb2_print_mmap(void);

#endif /* _NOVOS_MULTIBOOT2_H_ */
