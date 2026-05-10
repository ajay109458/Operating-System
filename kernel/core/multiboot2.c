#include "core/multiboot2.h"
#include "core/panic.h"
#include "core/printk.h"

mb2_parsed_t g_mb2;

static const char *mmap_type_str(uint32_t type) {
    switch (type) {
        case MB2_MMAP_AVAILABLE:   return "Available";
        case MB2_MMAP_RESERVED:    return "Reserved ";
        case MB2_MMAP_ACPI_RECLAM: return "ACPI Recl";
        case MB2_MMAP_ACPI_NVS:    return "ACPI NVS ";
        case MB2_MMAP_BAD_RAM:     return "Bad RAM  ";
        default:                   return "Unknown  ";
    }
}

void mb2_parse(uint32_t magic, void *mbi_phys) {
    if (magic != MULTIBOOT2_MAGIC) {
        PANIC("Invalid Multiboot2 magic: 0x%x (expected 0x%x)",
              magic, MULTIBOOT2_MAGIC);
    }

    mb2_info_t *info = (mb2_info_t *)mbi_phys;
    (void)info;  /* used for bounds checking in a full implementation */

    /* Walk the tag list */
    mb2_tag_t *tag = (mb2_tag_t *)((uint8_t *)mbi_phys + 8);

    while (tag->type != MB2_TAG_END) {
        switch (tag->type) {
            case MB2_TAG_CMDLINE:
                g_mb2.cmdline = (const char *)((uint8_t *)tag + sizeof(mb2_tag_t));
                break;

            case MB2_TAG_MMAP: {
                mb2_tag_mmap_t *mmap_tag = (mb2_tag_mmap_t *)tag;
                uint8_t *entry_ptr = (uint8_t *)tag + sizeof(mb2_tag_mmap_t);
                uint8_t *end_ptr   = (uint8_t *)tag + tag->size;
                uint32_t entry_sz  = mmap_tag->entry_size;

                while (entry_ptr < end_ptr && g_mb2.count < MB2_MMAP_MAX_ENTRIES) {
                    mb2_mmap_entry_t *e = (mb2_mmap_entry_t *)entry_ptr;
                    g_mb2.regions[g_mb2.count].base   = e->base_addr;
                    g_mb2.regions[g_mb2.count].length = e->length;
                    g_mb2.regions[g_mb2.count].type   = e->type;
                    g_mb2.count++;

                    g_mb2.total_bytes += e->length;
                    if (e->type == MB2_MMAP_AVAILABLE)
                        g_mb2.usable_bytes += e->length;

                    entry_ptr += entry_sz;
                }
                break;
            }

            case MB2_TAG_MODULE: {
                if (g_mb2.module_count < MB2_MAX_MODULES) {
                    mb2_tag_module_t *mod = (mb2_tag_module_t *)tag;
                    mb2_module_t *m = &g_mb2.modules[g_mb2.module_count++];
                    m->start   = (uint64_t)mod->mod_start;
                    m->end     = (uint64_t)mod->mod_end;
                    m->cmdline = (const char *)((uint8_t *)tag + sizeof(mb2_tag_module_t));
                    printk(KERN_INFO "MB2 module: 0x%08x–0x%08x '%s'\n",
                           mod->mod_start, mod->mod_end, m->cmdline);
                }
                break;
            }

            case MB2_TAG_FRAMEBUFFER: {
                mb2_tag_framebuffer_t *fb = (mb2_tag_framebuffer_t *)tag;
                g_mb2.fb_addr   = fb->fb_addr;
                g_mb2.fb_width  = fb->fb_width;
                g_mb2.fb_height = fb->fb_height;
                g_mb2.fb_pitch  = fb->fb_pitch;
                g_mb2.fb_bpp    = fb->fb_bpp;
                break;
            }

            default:
                break;
        }

        /* Tags are 8-byte aligned */
        tag = (mb2_tag_t *)((uint8_t *)tag + ALIGN_UP(tag->size, 8));
    }
}

void mb2_print_mmap(void) {
    printk(KERN_INFO "Memory map (%u regions):\n", g_mb2.count);
    printk("  %-18s  %-18s  %-10s  %s\n",
           "Base", "Length", "Type", "Description");
    printk("  %-18s  %-18s  %-10s  %s\n",
           "──────────────────", "──────────────────",
           "──────────", "───────────");

    for (uint32_t i = 0; i < g_mb2.count; i++) {
        mmap_region_t *r = &g_mb2.regions[i];
        printk("  %016x  %016x  %u           %s\n",
               r->base, r->length, r->type, mmap_type_str(r->type));
    }

    printk(KERN_INFO "Total:  %u MB   Usable: %u MB\n",
           (uint32_t)(g_mb2.total_bytes  >> 20),
           (uint32_t)(g_mb2.usable_bytes >> 20));
}
