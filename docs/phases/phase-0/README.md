# Phase 0 — Toolchain Setup

## What You'll Build

A reproducible build environment that can compile bare-metal x86_64 code, assemble NASM, run QEMU, and attach GDB. After this phase, `make run` produces a bootable disk image and launches QEMU.

## Prerequisites

- Linux, macOS, or Windows with WSL2 / Docker Desktop
- Basic command-line familiarity

## Background Theory

### Why a Cross-Compiler?

When you compile a C program normally, your compiler (`gcc`) targets your *host* machine — the OS you're running on. It links in your host's C runtime (glibc), assumes your OS provides `printf`, `malloc`, and `exit`.

An OS kernel can't use any of that. It is the runtime. It must be compiled as a *freestanding* binary that makes no assumptions about an underlying OS.

A **cross-compiler** is a GCC built to produce ELF binaries for a *different* target (`x86_64-elf`) — one with no OS at all. The target `x86_64-elf` means:
- ISA: x86_64
- Binary format: ELF64
- ABI: none (freestanding)

```
Host compiler:    x86_64-linux-gnu-gcc   → links glibc, targets Linux
Cross-compiler:   x86_64-elf-gcc         → bare metal, no libc
```

### ELF Binary Format

Every kernel file compiled with `x86_64-elf-gcc` produces an **ELF** (Executable and Linkable Format) file. An ELF contains:

```
ELF Header     — magic (0x7F 'E' 'L' 'F'), class (64-bit), entry point
Program Headers — segments: where to load, load address, permissions
Section Headers — sections: .text, .rodata, .data, .bss
```

Inspect your kernel ELF:
```bash
x86_64-elf-readelf -h build/kernel/novos.elf   # ELF header
x86_64-elf-readelf -l build/kernel/novos.elf   # program headers (load segments)
x86_64-elf-size   build/kernel/novos.elf       # section sizes
```

### Freestanding Mode

Compile flags explained:
```
-ffreestanding    — don't assume libc exists; don't include crt0
-nostdlib         — don't link libgcc stubs or libc
-mno-red-zone     — disable 128-byte "red zone" below RSP (kernel needs interrupt safety)
-mno-sse          — disable SSE (we don't save/restore SIMD registers in interrupts)
-O2               — optimize (the kernel must be small and fast)
```

## Architecture

```
Developer Machine
      │
      │  (cross-compiles)
      ▼
x86_64-elf-gcc ──► kernel.elf (no host OS deps)
x86_64-elf-ld  ──► links sections per linker.ld
nasm           ──► boot.bin (raw binary MBR)
dd             ──► novos.img (disk image)
      │
      │  (emulates)
      ▼
QEMU ──► boots novos.img ──► serial output to terminal
      │
      │  (debugs)
      ▼
GDB  ──► connects to QEMU GDB stub (port 1234)
         loads kernel symbols from novos.elf
```

## Setup

### Docker (Recommended)

```bash
make docker-build   # build once (~15 min on first run)
make docker-run     # enter the container
# Inside:
make run
```

### Native Linux

```bash
# Install system dependencies
sudo apt-get install -y build-essential bison flex libgmp3-dev libmpc-dev \
    libmpfr-dev texinfo nasm qemu-system-x86 gdb xorriso mtools grub-pc-bin

# Build cross-compiler (~20 min)
./toolchain/build-cross-compiler.sh

# Add to PATH
echo 'export PATH="/usr/local/cross/bin:$PATH"' >> ~/.bashrc
source ~/.bashrc

# Verify
x86_64-elf-gcc --version
nasm --version
qemu-system-x86_64 --version
```

### Windows (WSL2)

```powershell
# PowerShell: open WSL2
wsl
# Then follow the Linux instructions above
```

### macOS

```bash
brew install nasm qemu gdb
# Then run build-cross-compiler.sh (it detects macOS and uses Homebrew deps)
./toolchain/build-cross-compiler.sh
```

## Build System

```bash
make           # build everything
make run       # build + launch QEMU
make debug     # build + launch QEMU with GDB stub + attach GDB
make test      # boot headlessly, check NOVOS_TEST_PASS in serial output
make clean     # remove build/
make info      # show kernel section sizes
make dump      # disassemble kernel to build/kernel.asm
make help      # list all targets
```

## Milestone

After setup:
```
make run
```

Expected: QEMU window opens. Currently shows an empty black screen — the boot sector hasn't been written yet. That's Phase 1.

If QEMU doesn't find the disk: `No bootable device` → the disk image isn't created yet.  
If QEMU crashes immediately: check your cross-compiler with `x86_64-elf-gcc --version`.

## Exercises

### Beginner

1. Build the cross-compiler and verify with: `x86_64-elf-gcc -v`
2. Compile this C file with the cross-compiler and inspect the ELF:
   ```c
   // test.c
   void _start(void) { __asm__ volatile("hlt"); }
   ```
   ```bash
   x86_64-elf-gcc -ffreestanding -nostdlib -o test test.c
   x86_64-elf-readelf -a test
   ```
   What sections does it contain? What is the entry point?

3. Create a `Makefile` rule that prints the sizes of all sections in `novos.elf` using `x86_64-elf-size`.

### Intermediate

4. Read the Makefile and explain each compiler flag in `CFLAGS`. Which flag prevents using `printf`? Which prevents SSE? Why are these necessary?

5. Modify the Docker image to also install `valgrind` and explain why Valgrind can't be used directly in the kernel (but can be used on user-space tools like `mknovfs`).

### Challenge ★★★

6. Write a `Makefile` rule that generates a `compile_commands.json` file (clangd LSP database) from the kernel build. This enables autocomplete in any LSP-aware editor.

## Common Mistakes

| Mistake | Symptom | Fix |
|---------|---------|-----|
| Used system `gcc` instead of cross-compiler | Link error: undefined `__libc_start_main` | Use `x86_64-elf-gcc` |
| Missing `-mno-red-zone` | Mysterious corruption in interrupt handlers | Add `-mno-red-zone` to CFLAGS |
| Wrong `PATH` | `make: x86_64-elf-gcc: command not found` | Add `/usr/local/cross/bin` to PATH |
| QEMU version mismatch | Device model errors | Use QEMU 8.x or 9.x |

## Further Reading

- [OSDev Wiki: Setting Up GCC Cross-Compiler](https://wiki.osdev.org/GCC_Cross-Compiler)
- [OSDev Wiki: Bare Bones](https://wiki.osdev.org/Bare_Bones)
- [System V ABI for x86-64](https://gitlab.com/x86-psABIs/x86-64-ABI)
- [ELF-64 Object File Format](https://uclibc.org/docs/elf-64-gen.pdf)
