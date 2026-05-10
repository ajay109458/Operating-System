#include "fs/initrd/cpio.h"
#include "core/string.h"

/* Parse an 8-character ASCII hexadecimal field (no NUL separator). */
static uint32_t parse_hex8(const char *s) {
    uint32_t val = 0;
    for (int i = 0; i < 8; i++) {
        char c = s[i];
        uint32_t nib;
        if (c >= '0' && c <= '9')      nib = (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') nib = (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') nib = (uint32_t)(c - 'A' + 10);
        else nib = 0;
        val = (val << 4) | nib;
    }
    return val;
}

/* Round up to the next multiple of 4. */
static ALWAYS_INLINE size_t align4(size_t x) { return (x + 3) & ~3UL; }

void cpio_iter_init(cpio_iter_t *it, const void *base, size_t size) {
    it->base = (const uint8_t *)base;
    it->size = size;
    it->cur  = (const uint8_t *)base;
}

bool cpio_iter_next(cpio_iter_t *it, cpio_entry_t *entry) {
    const uint8_t *end = it->base + it->size;

    /* Need at least the 110-byte header */
    if (it->cur + sizeof(cpio_newc_hdr_t) > end) return false;

    const cpio_newc_hdr_t *hdr = (const cpio_newc_hdr_t *)it->cur;

    /* Verify magic */
    if (memcmp(hdr->magic, CPIO_NEWC_MAGIC, 6) != 0) return false;

    uint32_t namesize = parse_hex8(hdr->namesize);
    uint32_t filesize = parse_hex8(hdr->filesize);

    /* Filename starts immediately after the header */
    const char *name = (const char *)it->cur + sizeof(cpio_newc_hdr_t);

    /* File data starts after header + namesize, both rounded to 4-byte align */
    size_t hdr_and_name = align4(sizeof(cpio_newc_hdr_t) + namesize);
    const uint8_t *data_start = it->cur + hdr_and_name;

    /* Advance iterator past this record */
    it->cur = data_start + align4(filesize);

    /* Check for end-of-archive sentinel */
    if (namesize >= sizeof(CPIO_TRAILER) &&
        memcmp(name, CPIO_TRAILER, sizeof(CPIO_TRAILER) - 1) == 0) {
        return false;   /* normal end of archive */
    }

    entry->ino      = parse_hex8(hdr->ino);
    entry->mode     = parse_hex8(hdr->mode);
    entry->uid      = parse_hex8(hdr->uid);
    entry->gid      = parse_hex8(hdr->gid);
    entry->nlink    = parse_hex8(hdr->nlink);
    entry->mtime    = parse_hex8(hdr->mtime);
    entry->filesize = filesize;
    entry->name     = name;
    entry->data     = (filesize > 0) ? data_start : NULL;

    return true;
}
