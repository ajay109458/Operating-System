<div align="center">

```
  ███╗   ██╗ ██████╗ ██╗   ██╗ ██████╗ ███████╗
  ████╗  ██║██╔═══██╗██║   ██║██╔═══██╗██╔════╝
  ██╔██╗ ██║██║   ██║██║   ██║██║   ██║███████╗
  ██║╚██╗██║██║   ██║╚██╗ ██╔╝██║   ██║╚════██║
  ██║ ╚████║╚██████╔╝ ╚████╔╝ ╚██████╔╝███████║
  ╚═╝  ╚═══╝ ╚═════╝   ╚═══╝   ╚═════╝ ╚══════╝
```

**Build a real operating system from scratch. Understand computing at its core.**

[![Build](https://img.shields.io/github/actions/workflow/status/novos-dev/novos/ci.yml?branch=main&label=build&logo=github)](https://github.com/novos-dev/novos/actions)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Language: C](https://img.shields.io/badge/language-C11-blue?logo=c)](kernel/)
[![Assembly: NASM](https://img.shields.io/badge/asm-NASM-orange)](boot/)
[![Architecture: x86\_64](https://img.shields.io/badge/arch-x86__64-lightgrey?logo=intel)](kernel/arch/)
[![QEMU](https://img.shields.io/badge/emulator-QEMU-red?logo=qemu)](https://www.qemu.org/)
[![Phases complete](https://img.shields.io/badge/phases-9%20%2F%2018-brightgreen)](#progress)

</div>

---

NovOS is an educational operating system that guides you from a 512-byte bootloader all the way to a running shell — step by step, subsystem by subsystem.

It boots. It runs in QEMU. It teaches you how the kernel, memory manager, scheduler, filesystem, and network stack actually work — by making you implement them.

---

## Quick Start

```bash
# Option 1: Docker (no host toolchain needed)
make docker-build
make docker-run
# Inside the container:
make run

# Option 2: Native (Linux / macOS)
./toolchain/build-cross-compiler.sh   # ~20 min, one-time setup
make run
```

<details>
<summary>Expected boot output</summary>

```
  NovOS v0.1.0 "Nova" — Educational Operating System
  Build: May 09 2026 ...

  Parsing Multiboot2 info...
  Memory map (4 regions):
    0x0000000000000000  0x000000000009fc00  Available
    0x0000000000100000  0x0000000007ee0000  Available

  [INFO] PMM: 127 MB usable physical memory.
  [INFO] Initializing virtual memory manager...
  [INFO] Initializing kernel heap...
  [INFO] Installing IDT (256 vectors)...
  [INFO] Initializing 8259 PIC...
  [INFO] Configuring PIT at 1000 Hz...
  [INFO] Interrupts enabled.
  [INFO] Starting scheduler...
  [INFO] Process table ready (1024 slots).
  [INFO] Enabling SYSCALL/SYSRET interface...
  [INFO] Initializing VFS...
  [INFO] VFS: mounting initrd at '/'
  [INFO] Mounting procfs at '/proc'...
  [INFO] IPC primitives: pipe / semaphore / mutex OK.

  [NOVOS_TEST_PASS] Boot sequence complete.
  NovOS is running. Scheduler + Processes + IPC active.
```

</details>

---

## Progress

> **9 of 18 phases complete**

| | Phase | Status |
| --- | --- | --- |
| ✅ | 0 — Toolchain | Cross-compiler, QEMU, Make, Docker |
| ✅ | 1 — Bootloader | 512-byte MBR, BIOS INT 13h, LBA reads |
| ✅ | 2 — Long Mode | GDT, Protected → Long mode, 4-level paging |
| ✅ | 3 — Kernel Core | VGA, UART, printk, panic, Multiboot2 |
| ✅ | 4 — Interrupts | IDT, 8259 PIC, PIT, exceptions, IRQs |
| ✅ | 5 — Memory | PMM bitmap, VMM page tables, kmalloc, slab |
| ✅ | 6 — Scheduler | MLFQ (4 levels), context switch, kthreads |
| ✅ | 7 — Processes + IPC | fork, exec, signals, pipes, semaphores, mutex, condvar |
| ✅ | 8 — System Calls | SYSCALL/SYSRET, dispatch table, user-space safety |
| ✅ | 9 — Filesystem | VFS, initrd/CPIO, NovFS, procfs |
| 🔲 | 10 — Drivers | PCI enumeration, PS/2 keyboard, ATA/PIO disk |
| 🔲 | 11 — Networking | ARP, ICMP, UDP, TCP, BSD sockets |
| 🔲 | 12 — User Space | libc, crt0, malloc, ELF loader, init process |
| 🔲 | 13 — Shell | Lexer, parser, pipes, redirection, job control |
| 🔲 | 14 — ACPI + APIC | ACPI tables, local APIC, I/O APIC, timer |
| 🔲 | 15 — SMP | AP startup, per-CPU data, spinlocks, TLB shootdown |
| 🔲 | 16 — Security | Ring separation, SMEP/SMAP, seccomp-style filters |
| 🔲 | 17 — GUI | Framebuffer, window manager, event loop |
| 🔲 | 18 — RISC-V | Port to RISC-V (rv64gc), SBI firmware interface |

---

## What You'll Learn

<details>
<summary>Phase-by-phase curriculum</summary>

| Phase | Key Concepts |
| --- | --- |
| 0 — Toolchain | Cross-compilation, ELF format, GNU Make, QEMU flags |
| 1 — Bootloader | Real mode, BIOS interrupts, MBR, disk CHS/LBA |
| 2 — Long Mode | Segmentation, GDT, CR0/CR4 flags, page table setup |
| 3 — Kernel Core | VGA text mode, 16550 UART, variadic printf, Multiboot2 |
| 4 — Interrupts | IDT, IRET, PIC cascade, PIT frequency, exception handlers |
| 5 — Memory | Physical bitmap allocator, 4-level page tables, slab cache |
| 6 — Scheduler | MLFQ algorithm, CPU bursts, aging, TSS, context switch |
| 7 — Processes | PCB, fork/CoW, ELF exec, POSIX signals, wait queues, IPC |
| 8 — Syscalls | SYSCALL MSR, STAR/LSTAR/FMASK, syscall ABI, `copy_*_user` |
| 9 — Filesystem | VFS inode model, CPIO format, block allocation, procfs |
| 10 — Drivers | PCI config space, port I/O, DMA, PS/2 scancode sets |
| 11 — Networking | Ethernet frames, ARP, IP routing, TCP state machine |
| 12 — User Space | ELF dynamic linking, brk/mmap, libc, init/PID-1 |
| 13 — Shell | Recursive descent parsing, pipe chains, job control, signals |
| 14 — ACPI/APIC | RSDP/RSDT/MADT, IOAPIC routing, HPET, LAPIC timer |
| 15 — SMP | SIPI sequence, per-CPU GS base, lock-free queues |
| 16 — Security | CR4.SMEP/SMAP, ASLR, capabilities, seccomp |
| 17 — GUI | Linear framebuffer, dirty rects, compositing, font rendering |
| 18 — RISC-V | Hart, SBI, sv48 paging, PLIC, device tree |

</details>

---

## Repository Structure

```
novos/
├── boot/              # Stage 1 MBR + Stage 2 long-mode loader
├── kernel/
│   ├── arch/x86_64/  # VGA, serial, IDT, PIC, PIT, context switch
│   ├── core/         # printk, panic, string, Multiboot2
│   ├── mm/           # PMM, VMM, kheap, slab
│   ├── sched/        # MLFQ scheduler
│   ├── proc/         # Processes, signals, IPC (pipe/sem/mutex/condvar)
│   ├── syscall/      # SYSCALL entry, dispatch, sys_*.c handlers
│   └── fs/           # VFS core, initrd/CPIO, NovFS, procfs
├── user/             # libc, crt0, init, shell, utilities
├── tools/            # mknovfs (NovFS image creator), GDB scripts
├── tests/            # Unit + integration tests
├── docs/phases/      # Per-phase tutorials (theory → implementation → exercises)
├── toolchain/        # Dockerfile, devcontainer, build-cross-compiler.sh
└── scripts/          # run-qemu.sh, debug-qemu.sh, build-iso.sh
```

---

## Debugging

```bash
make debug   # QEMU with GDB stub on :1234, auto-attaches GDB
```

<details>
<summary>Custom GDB helpers</summary>

| Command | Description |
| --- | --- |
| `print-regs` | Formatted dump of all general-purpose registers |
| `print-cr` | Control registers CR0 / CR2 / CR3 / CR4 |
| `page-walk 0xaddr` | Trace 4-level page table walk for any virtual address |
| `dump-stack` | 16 quadwords from current RSP |

</details>

---

## Testing

```bash
make test   # headless QEMU — passes when serial output contains NOVOS_TEST_PASS
```

CI runs on every push via GitHub Actions (`.github/workflows/ci.yml`).

---

## Documentation

Full tutorials live in `docs/phases/phase-N/README.md`. Each one covers:

- **Theory** — how the hardware / concept actually works
- **Implementation** — step-by-step walkthrough of the code
- **Exercises** — beginner → intermediate → advanced ★★★
- **Debugging** — common mistakes and how to diagnose them

---

## Tools

| Tool | Location | Purpose |
| --- | --- | --- |
| `mknovfs` | `tools/mknovfs/` | Format + populate a NovFS raw disk image from a directory |
| GDB scripts | `tools/gdb-scripts/` | Page-walk, register dump, stack trace helpers |
| WASM build | `tools/wasm-build/` | Browser-based OS emulator (future) |

Build the host tools:

```bash
make mknovfs
./build/mknovfs sysroot/ build/disk.img 64   # 64 MB NovFS image
```

---

## Technology

| Layer | Technology |
|-------|-----------|
| Language | C11 + NASM assembly |
| Architecture | x86\_64 (RISC-V track planned for Phase 18) |
| Bootloader | Custom MBR → Stage2 → Multiboot2 |
| Emulator | QEMU (primary), Bochs (secondary) |
| Build | GNU Make |
| CI | GitHub Actions |
| Container | Docker + VSCode Dev Container |
| Docs | Markdown (VitePress planned) |

---

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) for setup instructions, code style, and the PR process.

Issues labeled `good-first-issue` are beginner-friendly — no OS experience required for documentation, tests, or GDB helper improvements.

---

## License

MIT — free to use, fork, and modify. Attribution appreciated.

---

<div align="center">

*NovOS — Build an operating system. Understand computing at its core.*

</div>
