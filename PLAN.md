# NovOS — Complete Project Plan

> Build a real, bootable educational operating system from scratch.  
> Beginner → Intermediate → Advanced. Every subsystem taught by building it.

---

## Table of Contents

1. [Vision](#1-vision-of-the-project)
2. [Technology Stack](#2-technology-stack-decisions)
3. [OS Roadmap (Phases 0–18)](#3-complete-operating-system-roadmap)
4. [Educational Curriculum](#4-educational-curriculum-design)
5. [Interactive Website](#5-interactive-website-architecture)
6. [Repository Structure](#6-github-repository-structure)
7. [Documentation Standards](#7-documentation-standards)
8. [Exercises](#8-exercises-and-hands-on-learning)
9. [Community Strategy](#9-community-growth-strategy)
10. [Long-Term Vision](#10-long-term-vision)

---

# 1. Vision of the Project

## Name

**NovOS** — "Nova" (a star being born). Signals learning, brightness, new beginnings.  
GitHub org: `novos-dev` | Domain: `novos.dev`

## Tagline

> "Build an operating system. Understand computing at its core."

## Branding

| Element | Value |
|---------|-------|
| Background | `#0d1117` |
| Primary | `#58a6ff` (electric blue) |
| Accent | `#3fb950` (terminal green) |
| Warning | `#f0883e` |
| Text | `#e6edf3` |
| Typography | Monospace (code) + Inter (prose) |

## Why Developers Star It

- It **actually runs** — real bootloader → kernel → shell in QEMU
- **Visual-first** — animated diagrams, browser-based simulators
- **Structured progression** — clear phases, pick up at any phase
- **Recruiter-visible** — completing phases builds a visible portfolio
- **Active community** — Discord, monthly challenges, Hall of Fame
- **Unique format** — full curriculum where the OS is the artifact

## Differentiators

| Project | Gap | NovOS Fills It |
|---------|-----|----------------|
| xv6 (MIT) | Great code, minimal teaching aids | Full visual curriculum + interactive site |
| OSDev wiki | Fragmented, no structured path | Phase-by-phase roadmap |
| Little OS Book | Text-only, outdated | MDX docs, embedded demos, animations |
| SerenityOS | Too advanced for learners | Beginner-gated phases |

---

# 2. Technology Stack Decisions

## Languages

| Layer | Language | Rationale |
|-------|----------|-----------|
| Bootloader | NASM (Intel syntax) | Readable x86 assembly, direct hardware access |
| Kernel | C (C11, -std=c11) | Industry standard, direct memory control |
| Low-level stubs | GAS inline asm | GCC-integrated, ISR stubs |
| User space | C + optional Rust (Phase 14+) | Rust track for advanced learners |
| Build scripts | Bash + GNU Make | Universal, no extra dependencies |
| Website | TypeScript / Next.js 15 | App Router, RSC, excellent MDX support |
| Simulators | C compiled to WASM | Same kernel code runs in the browser |

## Architecture

**Primary: x86_64**
- Learners can run on their own hardware
- Massive documentation (OSDev wiki, Intel SDM)
- Real-world relevance (servers, desktops)
- Mature QEMU/GDB support

**Optional track: RISC-V (Phase 14+)**
- Cleaner ISA, easier to understand
- Growing industry relevance
- `riscv-track` branch

## Bootloader

- **Phase 1–2:** Custom 512-byte MBR in NASM (teaches real-mode, BIOS)
- **Phase 3+:** GRUB2 with Multiboot2 (focus shifts to kernel)
- **Phase 14+:** Limine protocol (modern, stivale2-compatible)

## Build System

- **Phase 0–5:** GNU Make (learners see every compile flag)
- **Phase 6+:** CMake added for cross-compilation targets

## Emulators

| Tool | Use |
|------|-----|
| QEMU | Primary — fast, scriptable, GDB server built-in |
| Bochs | Debugging — hardware-accurate internal debugger |
| VirtualBox | User-facing demos — visual for beginners |
| v86 (JS/WASM) | Browser-based OS in the interactive website |

## Debugging Tools

- GDB + QEMU remote stub (primary)
- GDB dashboard (enhanced TUI)
- VSCode + native debug extension
- Bochs internal debugger
- Serial port logging (UART 0x3F8)
- QEMU monitor (`-monitor stdio`)
- `QEMU -d int,cpu_reset` for triple-fault diagnosis

## Documentation & Website

| Purpose | Tool |
|---------|------|
| Docs site | VitePress |
| Interactive docs | MDX + React components |
| Diagrams (in Markdown) | Mermaid |
| Custom visualizations | D3.js |
| Architecture sketches | Excalidraw (SVG committed) |
| PDF textbook | Typst |
| API reference | Doxygen |
| Website framework | Next.js 15 + Tailwind CSS v4 |
| Animations | Framer Motion + Rive |
| Browser emulator | v86 (WebAssembly x86) |
| Simulation state | Zustand |
| Hosting | Vercel |

---

# 3. Complete Operating System Roadmap

## Phase 0 — Toolchain Setup

**Goals:** Reproducible build environment, cross-compiler, QEMU, GDB.

**Concepts:** Cross-compiler necessity, ELF format, freestanding mode, QEMU networking.

**Files:**
```
toolchain/
  build-cross-compiler.sh
  Dockerfile
  .devcontainer/devcontainer.json
Makefile
scripts/
  run-qemu.sh
  debug-qemu.sh
  gdbinit
```

**Milestone:** QEMU launches and halts. Blank QEMU window = success.

---

## Phase 1 — Bootloader: Real Mode and BIOS

**Goals:** 512-byte MBR, print to screen (INT 10h), load sectors (INT 13h).

**Concepts:** x86 Real Mode (16-bit), segment:offset addressing, BIOS interrupts, MBR layout, 0x55AA signature, BIOS loads MBR at 0x7C00.

**Files:**
```
boot/stage1/
  boot.asm      # 512-byte MBR
  print.asm     # BIOS INT 10h video utilities
  disk.asm      # BIOS INT 13h disk read
  gdt.asm       # GDT definition
boot/stage2/
  stage2.asm    # Extended loader
  a20.asm       # A20 line enable
  detect_memory.asm  # E820 memory detection
```

**Milestone:** QEMU shows "NovOS Bootloader v0.1" on screen.

---

## Phase 2 — Protected Mode → Long Mode (64-bit)

**Goals:** GDT, A20 enable, 32-bit PM, CPUID, page tables, 64-bit LM.

**Concepts:** Segmentation (selectors, descriptors, rings), GDT structure, Protected vs Long Mode, PML4/PDPT/PD/PT paging, CPUID, CR0/CR3/CR4/EFER MSR.

**Files:**
```
boot/stage2/
  gdt.asm           # GDT: null, kernel code (64-bit), kernel data
  paging.asm        # Identity-map 4GB (2MB pages)
  long_mode.asm     # CPUID checks, EFER, CR0/CR4
  long_mode_entry.asm
kernel/
  kernel_entry.asm  # 64-bit trampoline → kernel_main()
  linker.ld         # KERNEL_VADDR = 0xFFFFFFFF80000000
```

**Milestone:** C `kernel_main()` executes in 64-bit long mode without crashing.

---

## Phase 3 — Basic Kernel Infrastructure

**Goals:** VGA output, UART serial, printk, kernel panic, Multiboot2 parsing.

**Concepts:** VGA text mode (0xB8000 MMIO), UART 16550 (I/O ports), freestanding libc, compiler support functions, Multiboot2 tag chain.

**Files:**
```
kernel/arch/x86_64/
  vga.c / vga.h       # VGA text: color, cursor, scroll
  serial.c / serial.h # UART 16550: 115200 baud
  io.h                # inb/outb inline asm
kernel/core/
  panic.c / panic.h   # kernel_panic() with register dump
  printk.c / printk.h # %s %d %x %p format support
  string.c / string.h # memcpy, memset, strlen, strcmp
  multiboot2.c        # Tag parser: memory map, modules
```

**Milestone:** "NovOS v0.0.1 booting..." on VGA + serial. Memory map printed.

---

## Phase 4 — Interrupts: IDT, PIC, Exceptions

**Goals:** IDT (256 vectors), 8259 PIC, CPU exceptions, PIT timer, keyboard IRQ.

**Concepts:** IDT gate descriptors, fault/trap/abort classification, PIC 8259 cascade (IRQ→vector remapping), IRET, error codes, spurious interrupts.

**Files:**
```
kernel/arch/x86_64/
  idt.c / idt.h        # IDT setup, LIDT
  idt_stubs.asm        # 256 assembly entry stubs
  interrupt.c / .h     # Dispatch table, handler registration
  pic.c / pic.h        # 8259 PIC: init, remap, EOI, mask
  pit.c / pit.h        # PIT channel 0: frequency divider, ticks
  exceptions.c         # #DE #GP #PF #DF handlers
```

**Milestone:** Timer fires 100Hz, counter in top-right VGA corner. Divide-by-zero → blue-screen panic.

---

## Phase 5 — Memory Management

**Goals:** PMM (bitmap), VMM (page table management), kernel heap (slab), page fault handler.

**Concepts:** Physical vs virtual addresses (paddr_t / vaddr_t), page frame tracking, buddy system, 4-level page walk, TLB coherence (INVLPG), heap fragmentation, slab allocator.

### 5A — Physical Memory Manager
```
kernel/mm/
  pmm.c / pmm.h      # Bitmap: alloc/free pages, mark reserved
  memory_map.c       # Parse E820 → init PMM
```

### 5B — Virtual Memory Manager
```
kernel/mm/
  vmm.c / vmm.h      # Map/unmap 4KB pages, TLB flush
  paging.c           # CR3, INVLPG, page fault handler
  vma.c              # Virtual Memory Areas
```

### 5C — Kernel Heap
```
kernel/mm/
  kheap.c / kheap.h  # kmalloc / kfree / krealloc
  slab.c / slab.h    # Object caches, slab reuse
```

**Milestone:** kmalloc/kfree working. Boot shows: "128MB total, 127MB free, 1MB reserved."

---

## Phase 6 — Scheduling

**Goals:** Cooperative → preemptive scheduling, Round-Robin, Priority, MLFQ, kthreads.

**Algorithms:** Round-Robin → Priority → MLFQ → CFS sketch.

**Files:**
```
kernel/sched/
  scheduler.c / .h       # schedule(), yield(), block(), unblock()
  runqueue.c / .h        # Priority queues, MLFQ levels
  context.c / .h         # Context switch save/restore
  context_switch.asm     # switch_context(from, to) — callee-saved regs
  timer.c / .h           # sleep(), timeout(), timer callbacks
  kthread.c / .h         # kthread_create, join, exit
  idle.c                 # HLT loop idle thread
```

**Milestone:** 3 threads print A/B/C concurrently. Gantt chart on serial port.

---

## Phase 7 — Processes and Threads

**Goals:** PCB/task_struct, fork(), exec(), signals, IPC (pipes, semaphores, mutexes).

**Concepts:** Process vs thread, fork+exec Unix model, copy-on-write, zombie processes, orphan adoption, signal disposition, wait queues.

**Files:**
```
kernel/proc/
  process.c / .h     # PCB: pid, state, address space, FDs, parent
  thread.c / .h      # Thread: tid, stack, registers
  fork.c             # fork() with CoW page tables
  exec.c             # exec() — load ELF, replace image
  exit.c / wait.c    # exit(), waitpid(), zombie reaping
  signal.c / .h      # Signal delivery, masks, sigreturn
  ipc/
    pipe.c / .h      # Ring buffer + blocking read/write
    semaphore.c / .h # down(), up(), wait queues
    mutex.c / .h     # Priority inheritance mutex
    condvar.c / .h   # Condition variables
```

**Milestone:** fork() → two independent processes. Zombie reaping demonstrated.

---

## Phase 8 — System Calls

**Goals:** SYSCALL/SYSRET interface, syscall table, argument validation, strace-style logging.

**Concepts:** SYSCALL vs INT 0x80, SWAPGS, ring 3→0 transition, pointer validation (access_ok), TOCTOU vulnerabilities, Linux x86_64 ABI.

**Files:**
```
kernel/syscall/
  syscall.c / .h      # Entry, dispatch, argument fetch
  syscall_table.c     # Function pointer table
  syscall_stubs.asm   # SYSCALL entry, SWAPGS, stack swap
  validation.c        # copy_from_user, copy_to_user, access_ok
  sys_io.c            # sys_read, write, open, close
  sys_proc.c          # sys_fork, exec, exit, wait, getpid
  sys_mm.c            # sys_mmap, munmap, brk
  sys_signal.c        # sys_signal, sigaction, kill, sigreturn
user/libc/
  syscall.asm         # syscall(number, args...) wrapper
  unistd.h            # Syscall numbers
```

**Milestone:** User-space `write(1, "Hello!\n", 7); exit(0);` runs on NovOS.

---

## Phase 9 — Filesystem

**Goals:** VFS abstraction, initrd, NovFS (ext2-like), procfs.

### 9A — VFS Layer
```
kernel/fs/
  vfs.c / vfs.h       # Superblock, inode, dentry, file ops
  vfs_inode.c         # Inode cache
  vfs_dentry.c        # Dentry cache, path lookup
  vfs_file.c          # FD table, open file table
  path.c              # Path resolution
```

### 9B — Initrd (CPIO)
```
kernel/fs/initrd/
  initrd.c            # Parse CPIO archive (read-only)
```

### 9C — NovFS (Custom Ext2-Like)
```
kernel/fs/novfs/
  novfs.c             # Superblock, magic, disk layout
  novfs_inode.c       # Inode bitmap + table, block pointers
  novfs_dir.c         # Directory entries
  novfs_block.c       # Block bitmap, allocation
  novfs_rw.c          # Read/write through block cache
tools/mknovfs/
  mknovfs.c           # Host tool: create NovFS disk images
```

### 9D — ProcFS
```
kernel/fs/procfs/
  procfs.c            # /proc virtual filesystem
  proc_pid.c          # /proc/PID/{status,maps,fd/}
  proc_meminfo.c      # /proc/meminfo
```

**Milestone:** Boot from initrd, `ls /`, create/read/write files, persist across reboots.

---

## Phase 10 — Drivers

**Goals:** Driver model, PS/2 keyboard/mouse, ATA/PIO disk, PCI enumeration.

**Files:**
```
kernel/drivers/
  driver.c / .h
  pci/pci.c           # PCI bus enumeration, config space
  input/ps2_keyboard.c
  input/ps2_mouse.c
  storage/ata_pio.c   # ATA PIO: identify, read/write sectors
  video/vga_fb.c      # SVGA framebuffer mode
```

**Milestone:** Type on keyboard → chars on screen. Boot from ATA disk. PCI listing at boot.

---

## Phase 11 — Networking

**Goals:** TCP/IP stack, ARP, ICMP, UDP, TCP state machine, socket API.

**Files:**
```
kernel/net/
  ethernet.c  arp.c  ip.c  icmp.c  udp.c  tcp.c  socket.c
  drivers/rtl8139.c   # RTL8139 NIC (QEMU-supported)
```

**Milestone:** `ping 10.0.2.2` works. Simple TCP connection established.

---

## Phase 12 — User Space

**Goals:** C runtime (crt0), libc subset, user-space malloc, init process, basic utilities.

**Files:**
```
user/libc/   crt0.asm  stdlib.c  stdio.c  string.c  unistd.c
user/init/   init.c
user/utils/  cat.c  ls.c  echo.c  ps.c  kill.c
```

---

## Phase 13 — Shell

**Goals:** Command execution, pipes, redirection, environment variables, job control.

**Files:**
```
user/sh/
  sh.c  lexer.c  parser.c  executor.c  builtin.c  readline.c  jobs.c
```

**Milestone:** Full interactive shell with pipes and redirection.

---

## Phase 14 — Advanced Topics

- ACPI (power, shutdown, reboot)
- APIC (replace 8259 PIC)
- High-resolution timers (HPET, TSC)
- ELF dynamic linker
- POSIX threads (pthreads)
- Kernel modules
- RISC-V track

---

## Phase 15 — Security

- KASLR (kernel address space layout randomization)
- Stack canaries
- SMEP / SMAP enforcement
- Capability-based security (simplified)
- Seccomp-like syscall filtering
- Mandatory Access Control basics

---

## Phase 16 — SMP / Multi-Core

- AP startup via APIC INIT/SIPI
- Per-CPU data structures
- Spinlocks, RCU concepts
- Per-CPU run queues, CPU migration
- Inter-Processor Interrupts (IPIs)
- TLB shootdown

---

## Phase 17 — GUI (Optional)

- VESA/GOP pixel framebuffer
- PSF bitmap font rendering
- Basic window compositor
- VT100 terminal emulator in a window

---

## Phase 18 — Packaging and Distribution

- Bootable ISO with GRUB
- initramfs packaging
- `make release` → `novos-v0.1.0.iso`
- VirtualBox/VMware images

---

# 4. Educational Curriculum Design

## 24-Week Learning Path

| Week | Phase | Topics | Deliverable |
|------|-------|---------|-------------|
| 1 | 0 | Toolchain, cross-compiler, QEMU | Cross-compiler builds, QEMU runs |
| 2 | 1 | Real mode, BIOS, MBR | Bootloader prints to screen |
| 3 | 2a | Protected mode, GDT | Enter 32-bit PM |
| 4 | 2b | Long mode, paging basics | Enter 64-bit LM |
| 5 | 3 | VGA, serial, printk, Multiboot2 | Kernel prints memory map |
| 6 | 4a | IDT, exceptions, PIC | Exception handlers work |
| 7 | 4b | Timer, keyboard IRQ | Timer ticks, keys print |
| 8 | 5a | Physical memory manager | PMM bitmap allocator |
| 9 | 5b | Virtual memory manager | Page mapping/unmapping |
| 10 | 5c | Kernel heap | kmalloc/kfree working |
| 11 | 6a | Cooperative scheduling | Two threads switching |
| 12 | 6b | Preemptive scheduling, MLFQ | Preemption working |
| 13 | 7a | Process model, PCB | Process creation |
| 14 | 7b | Fork, exec, wait | Fork works |
| 15 | 8 | System calls | write("hello") from user space |
| 16 | 9a | VFS layer | VFS interface |
| 17 | 9b | Initrd, NovFS | File read/write on disk |
| 18 | 10 | Keyboard driver, ATA | PCI enumeration |
| 19 | 11a | Network stack: IP, ICMP | Ping works |
| 20 | 11b | TCP/UDP, sockets | TCP connection |
| 21 | 12 | User space, libc, init | Programs run |
| 22 | 13 | Shell | Shell interactive |
| 23 | 15–16 | Security + SMP intro | KASLR, AP boot |
| 24 | 18 | ISO packaging, release | Bootable ISO |

## Difficulty Progression

```
Week 1–4:   BEGINNER     — assembly, registers, BIOS, mode switching
Week 5–8:   BEGINNER+    — C kernel, interrupts, basic memory
Week 9–14:  INTERMEDIATE — memory mgmt, scheduling, processes
Week 15–20: INTERMEDIATE+— syscalls, filesystem, networking
Week 21–24: ADVANCED     — user space, security, SMP
```

## Theory vs. Coding Balance

- **30%** Theory reading — docs, architecture docs, RFC-style explanations
- **50%** Implementation — writing code, running in QEMU, debugging
- **20%** Experimentation — breaking things intentionally, exploring variants

## Assignment Types

| Type | Frequency | Description |
|------|-----------|-------------|
| Concept Check | Weekly | 5-question quiz, auto-graded via GitHub Actions |
| Implementation Lab | Weekly | Implement a function/module; tests check behavior |
| Debug Lab | Every 2 weeks | Pre-broken kernel with 3 intentional bugs to find |
| Mini Project | Every 4 weeks | Larger self-contained implementation challenge |
| Challenge Problem ★★★ | Optional | Port NovOS to real hardware, implement hypervisor mode |

---

# 5. Interactive Website Architecture

## Pages

| Route | Description |
|-------|-------------|
| `/` | Home — boot animation, phase roadmap, GitHub stars, CTA |
| `/learn` | Phase navigator, difficulty tracks, progress tracker |
| `/explore` | Architecture explorer — D3.js component graph |
| `/visualize` | Interactive simulators hub |
| `/visualize/scheduler` | CPU scheduling Gantt chart simulator |
| `/visualize/memory` | Memory allocator canvas visualizer |
| `/visualize/paging` | 4-level page table walker |
| `/visualize/context-switch` | Context switch register/stack visualizer |
| `/visualize/filesystem` | NovFS disk layout + file tree explorer |
| `/visualize/strace` | System call tracer with ring diagram |
| `/visualize/network` | Packet construction and journey visualizer |
| `/playground` | NovOS running in browser (v86 + xterm.js) |
| `/docs` | VitePress documentation site |
| `/community` | Discord embed, Hall of Fame, monthly challenges |

## Simulator Architecture

Each simulator:
1. **UI layer:** React + Zustand (state), Framer Motion (transitions)
2. **Logic layer:** C kernel subsystem compiled to WASM via Emscripten
3. **Visualization layer:** D3.js / Pixi.js / CSS animations
4. **Export:** PNG/CSV/JSON output

## WASM Integration

```
tools/wasm-build/
  Makefile.wasm          # Emscripten build config
  exports.h              # C functions exported to JS
  scheduler_wasm.c       # Wraps kernel/sched/scheduler.c
  pmm_wasm.c             # Wraps kernel/mm/pmm.c
  novfs_wasm.c           # NovFS read/write in browser
```

Key insight: the **same C code** running in the kernel also runs in the browser simulator.

## Browser Playground (v86)

- Pre-compiled NovOS ISO served as static file
- Terminal via xterm.js
- Upload custom kernel ELF to run
- Real-time memory/CPU stats via v86 JavaScript API
- Checkpoint/restore kernel state

---

# 6. GitHub Repository Structure

```
novos/
├── .github/
│   ├── workflows/
│   │   ├── build.yml          # Build on every push
│   │   ├── test.yml           # QEMU integration tests
│   │   ├── docs.yml           # Deploy docs
│   │   └── release.yml        # Build ISO on tag
│   ├── ISSUE_TEMPLATE/
│   │   ├── bug_report.yml
│   │   ├── phase_question.yml
│   │   └── feature_request.yml
│   └── PULL_REQUEST_TEMPLATE.md
│
├── boot/
│   ├── stage1/                # MBR bootloader (NASM)
│   └── stage2/                # Long mode entry
│
├── kernel/
│   ├── arch/x86_64/           # Architecture-specific
│   ├── core/                  # printk, panic, init
│   ├── mm/                    # PMM, VMM, heap, slab
│   ├── sched/                 # Scheduler, threads
│   ├── proc/                  # Processes, signals, IPC
│   ├── syscall/               # Syscall interface
│   ├── fs/                    # VFS, NovFS, procfs
│   ├── net/                   # TCP/IP stack
│   ├── drivers/               # Keyboard, ATA, PCI
│   └── include/               # Public headers
│
├── user/
│   ├── libc/                  # Minimal C runtime
│   ├── init/                  # PID 1
│   ├── sh/                    # Shell
│   └── utils/                 # cat, ls, ps, echo, kill
│
├── tools/
│   ├── mknovfs/               # Filesystem image creator
│   ├── wasm-build/            # WASM simulator builds
│   └── gdb-scripts/           # GDB helpers
│
├── tests/
│   ├── unit/                  # C unit tests (host/QEMU)
│   ├── integration/           # QEMU integration tests
│   └── conformance/           # POSIX conformance subset
│
├── docs/
│   ├── phases/                # Per-phase docs
│   │   └── phase-N/
│   │       ├── README.md
│   │       ├── theory.md
│   │       ├── implementation.md
│   │       ├── exercises.md
│   │       └── debugging.md
│   ├── architecture/          # ADRs, RFCs
│   ├── reference/             # Syscall table, memory maps
│   └── assets/                # Diagrams, animations
│
├── website/                   # Next.js interactive site
│   ├── app/
│   ├── components/
│   ├── simulators/
│   └── public/
│
├── scripts/
│   ├── run-qemu.sh
│   ├── debug-qemu.sh
│   └── build-iso.sh
│
├── toolchain/
│   ├── Dockerfile
│   ├── .devcontainer/
│   └── build-cross-compiler.sh
│
├── Makefile
├── README.md
├── CONTRIBUTING.md
├── CODE_OF_CONDUCT.md
├── SECURITY.md
└── CHANGELOG.md
```

## Branching Strategy

```
main          — always buildable, tagged for releases
dev           — integration branch
phase/N-name  — phase development
fix/issue-NNN — bug fixes
feature/name  — new features
docs/topic    — documentation changes
riscv-track   — RISC-V architecture port
```

## Labels

```
Type:     bug, enhancement, documentation, question, good-first-issue
Phase:    phase/0 … phase/18
Priority: critical, high, medium, low
Area:     mm, sched, fs, net, drivers, arch, docs
Size:     XS, S, M, L, XL
```

## CI Testing Strategy

```bash
# Kernel writes test results to serial port
# Host CI reads serial, checks PASS/FAIL markers
qemu-system-x86_64 \
  -drive format=raw,file=disk.img \
  -serial file:test-output.txt \
  -display none \
  -no-reboot \
  -device isa-debug-exit,iobase=0xf4,iosize=0x04 \
  -m 512M
grep "NOVOS_TEST_PASS" test-output.txt
```

---

# 7. Documentation Standards

## Tutorial Structure (per phase)

```markdown
# Phase N: Topic Name

## What You'll Build
## Prerequisites
## Background Theory
## Architecture
## Implementation
  ### Step 1
  ### Step 2
## Testing
## Common Mistakes
## Debugging Guide
## Exercises
  ### Beginner
  ### Intermediate
  ### Challenge ★★★
## What's Next
## Further Reading
```

## Code Comment Rules

Only comment the non-obvious WHY:

```c
/* PIC EOI must be sent after reading ISR register — sending early causes
 * a spurious IRQ7 if the real interrupt is still asserted. See 8259A §3.4 */
outb(PIC_MASTER_CMD, PIC_EOI);
```

Never comment what the code already says. No task references in comments.

## Diagram Standards

| Diagram Type | Tool |
|---|---|
| Architecture | Excalidraw → SVG committed |
| Flowcharts | Mermaid in Markdown |
| Data structures | ASCII art in code + SVG in docs |
| Memory maps | Custom SVG with standard color palette |

## Memory Map Color Palette

- Reserved/ROM: `#ff6b6b`
- Kernel: `#4ecdc4`
- User space: `#45b7d1`
- Free: `#96ceb4`
- MMIO: `#ffeaa7`

## Architecture Decision Records (ADRs)

```
docs/architecture/decisions/
  ADR-001-x86_64-primary-architecture.md
  ADR-002-grub-multiboot2.md
  ADR-003-bitmap-pmm.md
```

## RFC System

Significant design changes go through RFC (GitHub Discussions → "RFC" category).  
Merged RFCs become ADRs.

---

# 8. Exercises and Hands-on Learning

## Beginner Exercises

- **B-01:** Print your name + student ID to VGA and serial simultaneously
- **B-02:** Colorful panic screen — red background, centered message, register table
- **B-03:** Memory detective — print total RAM, usable regions, kernel .text address
- **B-04:** Tick counter — PIT at 250Hz, update VGA corner each tick
- **B-05:** Keyboard echo — translate PS/2 scancodes, handle Shift/Caps/Backspace

## Intermediate Exercises

- **I-01:** Page table walker — trace PML4→PT→PA for any virtual address
- **I-02:** Scheduler benchmark — measure wait time, turnaround, context switch count
- **I-03:** Pipe producer-consumer — Fibonacci numbers through a kernel pipe
- **I-04:** Filesystem consistency check — verify bitmap vs. actual block usage
- **I-05:** Syscall auditor — ring buffer of all syscalls exposed via /proc

## Debugging Exercises

- **D-01:** Mysterious reboot — PMM allocates page 0 (contains IDT → triple fault)
- **D-02:** Invisible process — fork() missing sched_enqueue() call
- **D-03:** Corrupted stack — ISR doesn't preserve callee-saved registers
- **D-04:** Silent file — block cache dirty flag never set, writeback never happens
- **D-05:** Racing counter — counter++ is 3 instructions, no atomic operation

## Challenge Labs ★★★

- **CL-01:** Memory pressure simulation with LRU page replacement and swap file
- **CL-02:** POSIX conformance test suite for NovOS syscall subset
- **CL-03:** Scheduler optimization — minimize response time for mixed workloads

---

# 9. Community Growth Strategy

## Launch Strategy

**Pre-launch (2 weeks before):**
- Write all issues with "good first issue" labels
- Record 3-minute demo video (boot to shell in QEMU)
- Set up Discord: #welcome, #phase-N channels, #showcase, #jobs
- Prepare Hacker News "Show HN" draft

**Launch Day:**
1. "Show HN: NovOS — educational OS with browser simulator" (Tuesday 9am UTC)
2. Reddit: r/osdev, r/programming, r/compsci simultaneously
3. Twitter/X: 10-tweet thread with GIF of boot sequence
4. LinkedIn: targeting CS educators, systems engineers
5. Dev.to article: "I built an educational OS from scratch"

## Content Strategy

| Platform | Content | Frequency |
|---------|---------|-----------|
| YouTube | Phase-by-phase build series (15–20 min) | Weekly |
| Twitter/X | Progress GIFs, concept threads | 3×/week |
| Reddit | Technical deep-dives per phase | Per milestone |
| Dev.to / Medium | Long-form tutorials | Monthly |
| Discord | Live debugging sessions | Weekly |

## University Adoption

- "Teach with NovOS" kit: slides, rubrics, grading scripts, answer keys
- GitHub Classroom integration with auto-grading via QEMU CI
- Guest lectures at adopting universities
- NovOS Academic Program: listed on website with course link

## Contributor Ladder

```
Observer → Contributor → Maintainer → Core Team
```

- Monthly challenges with extra recognition
- Stickers mailed for first merged non-trivial PR
- Weekly office hours on Discord

---

# 10. Long-Term Vision

## Year 1 — Foundation
- Phases 0–13 complete and tested
- 500+ GitHub stars, 50+ contributors
- 5 university courses using NovOS
- Website with all Phase 1–13 simulators

## Year 2 — Ecosystem
- Extension registry at `extensions.novos.dev`
- NovOS Certification Program (3 levels)
- Cloud sandbox at `sandbox.novos.dev` (browser IDE + QEMU)
- RISC-V track mature as first-class target

## Year 3 — Platform
- AI-powered debugging assistant (Claude API with tool use)
- Interactive labs platform (`labs.novos.dev`)
- Browser emulator with kernel inspection API
- Unikernel track, microkernel experiment branch
- NovOS on FPGA (soft-core RISC-V)
- Formal verification track (Frama-C / CBMC)

---

## Implementation Status

| Phase | Status | Milestone |
|-------|--------|-----------|
| 0 — Toolchain | ✅ Complete | Cross-compiler, Docker, Makefile |
| 1 — Bootloader | ✅ Complete | MBR boots, prints to screen |
| 2 — Long Mode | ✅ Complete | 64-bit kernel entry |
| 3 — Kernel Core | ✅ Complete | VGA, serial, printk, panic |
| 4 — Interrupts | ✅ Complete | IDT, PIC, PIT, exceptions |
| 5 — Memory | ✅ Complete | PMM, VMM, heap, slab |
| 6 — Scheduler | ✅ Complete | RR, Priority, MLFQ, kthreads |
| 7 — Processes | 🔄 In Progress | fork, exec, signals, IPC |
| 8 — Syscalls | ⏳ Pending | Syscall interface |
| 9 — Filesystem | ⏳ Pending | VFS, initrd, NovFS |
| 10 — Drivers | ⏳ Pending | PCI, keyboard, ATA |
| 11 — Networking | ⏳ Pending | TCP/IP stack |
| 12 — User Space | ⏳ Pending | libc, init, utilities |
| 13 — Shell | ⏳ Pending | Interactive shell |
| 14–18 — Advanced | ⏳ Pending | Security, SMP, GUI, release |

---

*NovOS — Build an operating system. Understand computing at its core.*
