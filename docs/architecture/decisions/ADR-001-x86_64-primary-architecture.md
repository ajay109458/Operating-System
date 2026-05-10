# ADR-001: Use x86_64 as Primary Architecture

## Status

Accepted

## Date

2026-05-09

## Context

NovOS needs a target CPU architecture. The main candidates are:
- x86_64 (AMD64)
- ARM64 (AArch64)
- RISC-V (RV64GC)

The choice affects: emulator availability, documentation density, learner hardware access, ISA complexity, and real-world relevance.

## Decision

Use **x86_64** as the primary target architecture.

Add a **RISC-V optional track** (Phase 14+) on a separate branch for learners who want to explore a cleaner ISA.

## Rationale

### For x86_64

1. **Learner hardware access** — most students own x86_64 laptops/desktops. They can eventually boot NovOS on physical hardware.
2. **Documentation depth** — the OSDev wiki, Intel SDM, AMD APM, and thousands of blog posts cover x86_64 OS development in enormous detail.
3. **QEMU/GDB maturity** — x86_64 emulation in QEMU is the most stable and feature-complete. GDB integration is excellent.
4. **Real-world relevance** — the majority of servers, cloud VMs, and developer workstations run x86_64. Understanding this architecture has direct career value.
5. **Educational value of "cruft"** — while x86 legacy complexity is a burden in production, it's *educational*: real mode, A20 line, BIOS, GDT/IDT are historically significant and widely documented.

### Against x86_64

1. **ISA complexity** — thousands of instructions, variable-length encoding, legacy modes (real → protected → long).
2. **Segmentation** — GDT setup is necessary boilerplate before doing anything interesting.
3. **Historical baggage** — 8259 PIC, PIT, PS/2 are 40-year-old hardware models.

### For RISC-V (as secondary)

1. **Cleaner ISA** — the full unprivileged spec is ~300 pages; x86_64 SDM is ~5000 pages.
2. **Growing relevance** — RISC-V servers (SiFive, Alibaba T-Head), embedded (ESP32-P4, GD32V), and academic research.
3. **No legacy mode** — start in M-mode, jump straight to S-mode. No real mode.
4. **Educational** — ideal for teaching ISA fundamentals and privilege levels.

## Consequences

**Positive:**
- Large existing body of tutorials learners can reference alongside NovOS.
- Learners can apply knowledge directly to Linux kernel source code.
- Can eventually boot on a real x86_64 machine.

**Negative:**
- Real mode and protected mode transition adds 2 phases of boilerplate before the interesting kernel work begins.
- Some students may be frustrated by x86 quirks (A20, GDT descriptor format, etc.).

**Mitigations:**
- GRUB/Multiboot2 integration (Phase 3+) skips real mode entirely for learners who want to focus on the kernel.
- RISC-V track allows comparison with a cleaner architecture.

## References

- [Intel SDM Vol 3A — System Programming Guide](https://www.intel.com/content/www/us/en/developer/articles/technical/intel-sdm.html)
- [OSDev Wiki: X86-64](https://wiki.osdev.org/X86-64)
- [RISC-V Privileged ISA Specification](https://github.com/riscv/riscv-isa-manual)
