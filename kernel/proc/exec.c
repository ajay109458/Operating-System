#include "proc/exec.h"
#include "proc/process.h"
#include "mm/kheap.h"
#include "mm/pmm.h"
#include "mm/vmm.h"
#include "core/panic.h"
#include "core/printk.h"
#include "core/string.h"

/* ELF64 header and program header structures */
#define ELF_MAGIC      0x464C457FU   /* "\x7FELF" little-endian */
#define ET_EXEC        2             /* ELF type: executable */
#define PT_LOAD        1             /* loadable segment */
#define PT_INTERP      3             /* dynamic linker path */

typedef struct PACKED {
    uint32_t e_magic;
    uint8_t  e_class;       /* 2 = 64-bit */
    uint8_t  e_data;        /* 1 = little-endian */
    uint8_t  e_version;
    uint8_t  e_osabi;
    uint8_t  e_abiversion;
    uint8_t  _pad[7];
    uint16_t e_type;
    uint16_t e_machine;     /* 0x3E = x86_64 */
    uint32_t e_version2;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
} elf64_hdr_t;

typedef struct PACKED {
    uint32_t p_type;
    uint32_t p_flags;       /* PF_R=4, PF_W=2, PF_X=1 */
    uint64_t p_offset;      /* offset in file */
    uint64_t p_vaddr;       /* virtual address */
    uint64_t p_paddr;       /* physical address (ignored) */
    uint64_t p_filesz;      /* bytes in file */
    uint64_t p_memsz;       /* bytes in memory (p_memsz - p_filesz = BSS) */
    uint64_t p_align;       /* alignment */
} elf64_phdr_t;

#define PF_X  1
#define PF_W  2
#define PF_R  4

/* User-space stack layout:
 *   HIGH ADDRESS
 *   envp strings
 *   argv strings
 *   padding to 16-byte align
 *   NULL (end of envp)
 *   envp[n]...envp[0]
 *   NULL (end of argv)
 *   argv[argc-1]...argv[0]
 *   argc
 *   LOW ADDRESS   ← RSP when _start() is called
 */

#define USER_STACK_TOP   0x00007FFFFFFFFFFF
#define USER_STACK_SIZE  (8 * 1024 * 1024)   /* 8MB user stack */

static int elf_validate(const elf64_hdr_t *hdr, size_t size) {
    if (size < sizeof(elf64_hdr_t))        return -1;
    if (hdr->e_magic != ELF_MAGIC)         return -1;
    if (hdr->e_class != 2)                 return -1;   /* must be 64-bit */
    if (hdr->e_data  != 1)                 return -1;   /* must be little-endian */
    if (hdr->e_type  != ET_EXEC)           return -1;   /* must be executable */
    if (hdr->e_machine != 0x3E)            return -1;   /* must be x86_64 */
    if (hdr->e_phentsize != sizeof(elf64_phdr_t)) return -1;
    return 0;
}

static uint64_t map_flags(uint32_t p_flags) {
    uint64_t f = PTE_PRESENT | PTE_USER;
    if (p_flags & PF_W) f |= PTE_WRITABLE;
    if (!(p_flags & PF_X)) f |= PTE_NX;
    return f;
}

int proc_exec_elf(const void *elf_data, size_t elf_size,
                  const char **argv, const char **envp) {
    process_t *proc = g_current_proc;
    if (!proc) return -1;

    const elf64_hdr_t *hdr = (const elf64_hdr_t *)elf_data;
    if (elf_validate(hdr, elf_size) != 0) {
        printk(KERN_ERR "exec: invalid ELF binary\n");
        return -8;   /* -ENOEXEC */
    }

    /* Create a fresh address space for the new image */
    paddr_t new_pml4 = vmm_new_address_space();
    paddr_t old_pml4 = proc->pml4_phys;

    /* Switch to the new page tables so we can map into it */
    vmm_switch_cr3(new_pml4);
    proc->pml4_phys = new_pml4;

    /* Load PT_LOAD segments */
    const elf64_phdr_t *phdr = (const elf64_phdr_t *)((uint8_t *)elf_data + hdr->e_phoff);
    for (uint16_t i = 0; i < hdr->e_phnum; i++) {
        if (phdr[i].p_type != PT_LOAD) continue;

        vaddr_t seg_vaddr = PAGE_ALIGN_DOWN(phdr[i].p_vaddr);
        vaddr_t seg_end   = PAGE_ALIGN_UP(phdr[i].p_vaddr + phdr[i].p_memsz);
        uint64_t flags    = map_flags(phdr[i].p_flags);

        /* Map pages for this segment */
        for (vaddr_t va = seg_vaddr; va < seg_end; va += PAGE_SIZE) {
            paddr_t pa = pmm_alloc_page();
            memset((void *)(uintptr_t)pa, 0, PAGE_SIZE);
            vmm_map(va, pa, flags);
        }

        /* Copy segment data from ELF */
        memcpy((void *)(uintptr_t)phdr[i].p_vaddr,
               (uint8_t *)elf_data + phdr[i].p_offset,
               phdr[i].p_filesz);
        /* BSS (p_memsz > p_filesz) is already zero from the page allocation */
    }

    /* Set up user stack */
    vaddr_t stack_top = PAGE_ALIGN_DOWN(USER_STACK_TOP);
    vaddr_t stack_bot = stack_top - USER_STACK_SIZE;
    for (vaddr_t va = stack_bot; va < stack_top; va += PAGE_SIZE) {
        paddr_t pa = pmm_alloc_page();
        memset((void *)(uintptr_t)pa, 0, PAGE_SIZE);
        vmm_map(va, pa, PTE_PRESENT | PTE_WRITABLE | PTE_USER | PTE_NX);
    }

    /* Build argc/argv/envp on the user stack */
    uint8_t *sp = (uint8_t *)(uintptr_t)stack_top;

    int argc = 0;
    if (argv) while (argv[argc]) argc++;
    int envc = 0;
    if (envp) while (envp[envc]) envc++;

    /* Copy strings */
    uint64_t *argv_ptrs = kzalloc((argc + 1) * sizeof(uint64_t));
    uint64_t *envp_ptrs = kzalloc((envc + 1) * sizeof(uint64_t));

    for (int i = argc - 1; i >= 0; i--) {
        size_t len = strlen(argv[i]) + 1;
        sp -= len;
        memcpy(sp, argv[i], len);
        argv_ptrs[i] = (uint64_t)(uintptr_t)sp;
    }
    for (int i = envc - 1; i >= 0; i--) {
        size_t len = strlen(envp[i]) + 1;
        sp -= len;
        memcpy(sp, envp[i], len);
        envp_ptrs[i] = (uint64_t)(uintptr_t)sp;
    }

    /* Align to 8 bytes */
    sp = (uint8_t *)((uintptr_t)sp & ~7UL);

    /* Push envp, argv, argc */
    sp -= sizeof(uint64_t);  *(uint64_t *)sp = 0;                   /* NULL envp terminator */
    for (int i = envc - 1; i >= 0; i--) {
        sp -= sizeof(uint64_t); *(uint64_t *)sp = envp_ptrs[i];
    }
    sp -= sizeof(uint64_t);  *(uint64_t *)sp = 0;                   /* NULL argv terminator */
    for (int i = argc - 1; i >= 0; i--) {
        sp -= sizeof(uint64_t); *(uint64_t *)sp = argv_ptrs[i];
    }
    sp -= sizeof(uint64_t);  *(uint64_t *)sp = (uint64_t)argc;      /* argc */

    kfree(argv_ptrs);
    kfree(envp_ptrs);

    /* Update process metadata */
    if (argv && argv[0]) strncpy(proc->name, argv[0], sizeof(proc->name) - 1);
    proc->brk = proc->brk_start;

    /* Free old address space (would use old_pml4, simplified here) */
    (void)old_pml4;

    /* Update thread's RSP and RIP to start the user program */
    if (proc->thread) {
        proc->thread->context.rsp = (uint64_t)(uintptr_t)sp;
        proc->thread->context.rip = hdr->e_entry;
    }

    printk(KERN_INFO "exec: loaded ELF entry=0x%016x, RSP=0x%016x\n",
           hdr->e_entry, (uint64_t)(uintptr_t)sp);
    return 0;
}

int proc_execve(const char *path, const char **argv, const char **envp) {
    /* In Phase 9, this will look up `path` in the VFS.
     * For now, return ENOSYS — the initrd exec path uses proc_exec_elf directly. */
    (void)path; (void)argv; (void)envp;
    printk(KERN_WARN "execve('%s'): VFS not yet implemented (Phase 9)\n", path);
    return -38;   /* -ENOSYS */
}
