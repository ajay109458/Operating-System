# NovOS Root Makefile
#
# Targets:
#   make          — build everything (bootloader + kernel + disk image)
#   make run      — build and launch in QEMU
#   make debug    — build, launch QEMU with GDB stub, then open GDB
#   make test     — run integration tests in QEMU headless
#   make clean    — remove build artifacts
#   make iso      — produce a GRUB-bootable ISO (requires xorriso + grub)
#   make docker-build — build the dev Docker image
#   make docker-run   — run an interactive dev container
#
# Prerequisites (native build):
#   x86_64-elf-gcc, x86_64-elf-ld, nasm, qemu-system-x86_64, gdb
#   Run ./toolchain/build-cross-compiler.sh to install the cross-compiler.
#   Or use Docker: make docker-run

# ── Toolchain ─────────────────────────────────────────────────────────────────

CROSS   ?= x86_64-elf
CC      := $(CROSS)-gcc
LD      := $(CROSS)-ld
AS      := nasm
AR      := $(CROSS)-ar
OBJCOPY := $(CROSS)-objcopy
OBJDUMP := $(CROSS)-objdump

# ── Directories ───────────────────────────────────────────────────────────────

BUILD_DIR   := build
BOOT_DIR    := boot
KERNEL_DIR  := kernel
USER_DIR    := user

BOOT_BUILD   := $(BUILD_DIR)/boot
KERNEL_BUILD := $(BUILD_DIR)/kernel
USER_BUILD   := $(BUILD_DIR)/user

# ── Output artifacts ──────────────────────────────────────────────────────────

DISK_IMG   := $(BUILD_DIR)/novos.img
KERNEL_ELF := $(KERNEL_BUILD)/novos.elf
BOOT_BIN   := $(BOOT_BUILD)/boot.bin
STAGE2_BIN := $(BOOT_BUILD)/stage2.bin

# ── Compiler flags ────────────────────────────────────────────────────────────

CFLAGS := \
    -std=c11            \
    -ffreestanding      \
    -fno-stack-protector \
    -fno-builtin        \
    -mno-red-zone       \
    -mno-mmx            \
    -mno-sse            \
    -mno-sse2           \
    -m64                \
    -Wall               \
    -Wextra             \
    -Werror             \
    -Wno-unused-parameter \
    -O2                 \
    -g                  \
    -I$(KERNEL_DIR)/include \
    -I$(KERNEL_DIR)

# Debug build: add extra checks
ifdef DEBUG
    CFLAGS += -DNOVOS_DEBUG=1 -DNOVOS_TRACE=1
endif

ASFLAGS := -f elf64 -g -F dwarf

# Boot-sector assembler flags (raw binary, 16-bit mode)
BOOT_ASFLAGS := -f bin

LDFLAGS := \
    -T $(KERNEL_DIR)/linker.ld \
    -nostdlib                  \
    -z max-page-size=0x1000

# ── Kernel source files ───────────────────────────────────────────────────────

KERNEL_C_SRCS := \
    $(KERNEL_DIR)/arch/x86_64/vga.c        \
    $(KERNEL_DIR)/arch/x86_64/serial.c     \
    $(KERNEL_DIR)/arch/x86_64/idt.c        \
    $(KERNEL_DIR)/arch/x86_64/pic.c        \
    $(KERNEL_DIR)/arch/x86_64/pit.c        \
    $(KERNEL_DIR)/arch/x86_64/exceptions.c \
    $(KERNEL_DIR)/arch/x86_64/interrupt.c  \
    $(KERNEL_DIR)/core/printk.c            \
    $(KERNEL_DIR)/core/panic.c             \
    $(KERNEL_DIR)/core/string.c            \
    $(KERNEL_DIR)/core/multiboot2.c        \
    $(KERNEL_DIR)/mm/pmm.c                 \
    $(KERNEL_DIR)/mm/vmm.c                 \
    $(KERNEL_DIR)/mm/kheap.c               \
    $(KERNEL_DIR)/mm/slab.c                \
    $(KERNEL_DIR)/sched/scheduler.c        \
    $(KERNEL_DIR)/proc/pid.c               \
    $(KERNEL_DIR)/proc/process.c           \
    $(KERNEL_DIR)/proc/fork.c              \
    $(KERNEL_DIR)/proc/exec.c              \
    $(KERNEL_DIR)/proc/exit.c              \
    $(KERNEL_DIR)/proc/signal.c            \
    $(KERNEL_DIR)/proc/ipc/pipe.c          \
    $(KERNEL_DIR)/proc/ipc/semaphore.c     \
    $(KERNEL_DIR)/proc/ipc/mutex.c         \
    $(KERNEL_DIR)/proc/ipc/condvar.c       \
    $(KERNEL_DIR)/proc/ipc/pipe_file.c     \
    $(KERNEL_DIR)/fs/vfs.c                 \
    $(KERNEL_DIR)/fs/initrd/cpio.c         \
    $(KERNEL_DIR)/fs/initrd/initrd.c       \
    $(KERNEL_DIR)/fs/novfs/novfs.c         \
    $(KERNEL_DIR)/fs/procfs/procfs.c       \
    $(KERNEL_DIR)/syscall/validation.c     \
    $(KERNEL_DIR)/syscall/syscall_table.c  \
    $(KERNEL_DIR)/syscall/sys_io.c         \
    $(KERNEL_DIR)/syscall/sys_proc.c       \
    $(KERNEL_DIR)/syscall/sys_mm.c         \
    $(KERNEL_DIR)/syscall/sys_signal.c     \
    $(KERNEL_DIR)/core/kernel_main.c

KERNEL_ASM_SRCS := \
    $(KERNEL_DIR)/arch/x86_64/idt_stubs.asm      \
    $(KERNEL_DIR)/arch/x86_64/context_switch.asm  \
    $(KERNEL_DIR)/syscall/syscall_stubs.asm        \
    $(KERNEL_DIR)/kernel_entry.asm

KERNEL_C_OBJS   := $(patsubst $(KERNEL_DIR)/%.c,   $(KERNEL_BUILD)/%.o, $(KERNEL_C_SRCS))
KERNEL_ASM_OBJS := $(patsubst $(KERNEL_DIR)/%.asm,  $(KERNEL_BUILD)/%.o, $(KERNEL_ASM_SRCS))
KERNEL_OBJS     := $(KERNEL_C_OBJS) $(KERNEL_ASM_OBJS)

# ── QEMU settings ─────────────────────────────────────────────────────────────

QEMU := qemu-system-x86_64
QEMU_MEMORY  := 512M
QEMU_FLAGS   := \
    -drive format=raw,file=$(DISK_IMG),index=0,media=disk \
    -m $(QEMU_MEMORY)       \
    -serial stdio           \
    -no-reboot              \
    -no-shutdown

QEMU_DEBUG_FLAGS := $(QEMU_FLAGS) \
    -s                      \
    -S                      \
    -d int,cpu_reset        \
    -D $(BUILD_DIR)/qemu.log

QEMU_TEST_FLAGS := \
    -drive format=raw,file=$(DISK_IMG),index=0,media=disk \
    -m $(QEMU_MEMORY)       \
    -serial file:$(BUILD_DIR)/serial.log \
    -display none           \
    -no-reboot              \
    -device isa-debug-exit,iobase=0xf4,iosize=0x04

# ── Phony targets ─────────────────────────────────────────────────────────────

MKNOVFS_SRC := tools/mknovfs/mknovfs.c
MKNOVFS_BIN := $(BUILD_DIR)/mknovfs

.PHONY: all run debug test clean iso \
        docker-build docker-run \
        dump info setup help mknovfs

all: $(DISK_IMG) mknovfs

mknovfs: $(MKNOVFS_BIN)

$(MKNOVFS_BIN): $(MKNOVFS_SRC)
	@mkdir -p $(dir $@)
	@echo "[CC ] $< (host tool)"
	gcc -std=c11 -Wall -Wextra -O2 -o $@ $<

# ── Disk image ────────────────────────────────────────────────────────────────

$(DISK_IMG): $(BOOT_BIN) $(STAGE2_BIN) $(KERNEL_ELF)
	@mkdir -p $(BUILD_DIR)
	@echo "[IMG] Creating disk image: $@"
	@# Create a 64MB blank disk image
	dd if=/dev/zero of=$@ bs=512 count=131072 status=none
	@# Write MBR (boot sector)
	dd if=$(BOOT_BIN) of=$@ conv=notrunc status=none
	@# Write stage2 starting at sector 1
	dd if=$(STAGE2_BIN) of=$@ bs=512 seek=1 conv=notrunc status=none
	@# Write kernel ELF starting at sector 16 (8KB offset)
	dd if=$(KERNEL_ELF) of=$@ bs=512 seek=16 conv=notrunc status=none
	@echo "[IMG] Disk image ready: $@ ($(shell du -h $@ | cut -f1))"

# ── Boot sector ───────────────────────────────────────────────────────────────

$(BOOT_BIN): $(BOOT_DIR)/stage1/boot.asm \
             $(BOOT_DIR)/stage1/print.asm \
             $(BOOT_DIR)/stage1/disk.asm
	@mkdir -p $(BOOT_BUILD)
	@echo "[AS ] $<"
	$(AS) -f bin -I $(BOOT_DIR)/stage1 -o $@ $<
	@# Verify exactly 512 bytes
	@if [ $$(stat -c%s $@ 2>/dev/null || stat -f%z $@) -ne 512 ]; then \
	    echo "[ERR] Boot sector must be exactly 512 bytes!"; exit 1; fi
	@echo "[OK ] Boot sector: 512 bytes, signature $$(xxd -s 510 -l 2 $@ | awk '{print $$2$$3}')"

# ── Stage 2 loader ────────────────────────────────────────────────────────────

$(STAGE2_BIN): $(BOOT_DIR)/stage2/stage2.asm \
               $(BOOT_DIR)/stage2/a20.asm     \
               $(BOOT_DIR)/stage2/gdt.asm     \
               $(BOOT_DIR)/stage2/paging.asm  \
               $(BOOT_DIR)/stage2/long_mode.asm
	@mkdir -p $(BOOT_BUILD)
	@echo "[AS ] $<"
	$(AS) -f bin -I $(BOOT_DIR)/stage2 -o $@ $<

# ── Kernel ELF ────────────────────────────────────────────────────────────────

$(KERNEL_ELF): $(KERNEL_OBJS) $(KERNEL_DIR)/linker.ld
	@mkdir -p $(dir $@)
	@echo "[LD ] $@"
	$(LD) $(LDFLAGS) -o $@ $(KERNEL_OBJS)

# Compile kernel C sources
$(KERNEL_BUILD)/%.o: $(KERNEL_DIR)/%.c
	@mkdir -p $(dir $@)
	@echo "[CC ] $<"
	$(CC) $(CFLAGS) -c -o $@ $<

# Assemble kernel ASM sources (64-bit ELF)
$(KERNEL_BUILD)/%.o: $(KERNEL_DIR)/%.asm
	@mkdir -p $(dir $@)
	@echo "[AS ] $<"
	$(AS) $(ASFLAGS) -o $@ $<

# ── Run / Debug ───────────────────────────────────────────────────────────────

run: $(DISK_IMG)
	@echo "[QEMU] Launching NovOS... (Ctrl+A X to exit)"
	$(QEMU) $(QEMU_FLAGS)

debug: $(DISK_IMG)
	@echo "[QEMU] Debug mode: GDB stub on port 1234"
	@echo "[GDB ] Connecting in 1 second..."
	$(QEMU) $(QEMU_DEBUG_FLAGS) &
	@sleep 1
	gdb -x tools/gdb-scripts/gdbinit $(KERNEL_ELF)

test: $(DISK_IMG)
	@echo "[TEST] Running integration tests..."
	@mkdir -p $(BUILD_DIR)
	$(QEMU) $(QEMU_TEST_FLAGS); EXIT=$$?; \
	if grep -q "NOVOS_TEST_PASS" $(BUILD_DIR)/serial.log 2>/dev/null; then \
	    echo "[PASS] All tests passed."; \
	else \
	    echo "[FAIL] Tests failed. See $(BUILD_DIR)/serial.log"; \
	    cat $(BUILD_DIR)/serial.log 2>/dev/null; \
	    exit 1; \
	fi

# ── Utility targets ───────────────────────────────────────────────────────────

clean:
	@echo "[CLN] Removing build artifacts..."
	rm -rf $(BUILD_DIR)

iso: $(KERNEL_ELF)
	@echo "[ISO] Building bootable ISO (requires grub-mkrescue + xorriso)..."
	@./scripts/build-iso.sh

dump: $(KERNEL_ELF)
	@echo "[DUMP] Disassembly → $(BUILD_DIR)/kernel.asm"
	@mkdir -p $(BUILD_DIR)
	$(OBJDUMP) -d -M intel $(KERNEL_ELF) > $(BUILD_DIR)/kernel.asm
	@echo "[DUMP] Symbol table → $(BUILD_DIR)/kernel.sym"
	$(OBJDUMP) -t $(KERNEL_ELF) | sort > $(BUILD_DIR)/kernel.sym

info: $(KERNEL_ELF)
	@echo "=== Kernel ELF info ==="
	$(OBJDUMP) -f $(KERNEL_ELF)
	@echo ""
	@echo "=== Section sizes ==="
	$(CROSS)-size $(KERNEL_ELF)

setup:
	@echo "Checking build dependencies..."
	@command -v $(CC) >/dev/null 2>&1 || \
	    (echo "Cross-compiler not found. Run: ./toolchain/build-cross-compiler.sh"; exit 1)
	@command -v $(AS) >/dev/null 2>&1 || (echo "nasm not found. Install: apt install nasm"; exit 1)
	@command -v $(QEMU) >/dev/null 2>&1 || \
	    (echo "QEMU not found. Install: apt install qemu-system-x86"; exit 1)
	@echo "All dependencies found."

docker-build:
	docker build -t novos-dev toolchain/

docker-run:
	docker run --rm -it \
	    -v "$(shell pwd)":/novos \
	    --device=/dev/kvm \
	    novos-dev

help:
	@echo "NovOS Build System"
	@echo ""
	@echo "Targets:"
	@echo "  make           Build kernel + disk image"
	@echo "  make run       Build and launch in QEMU"
	@echo "  make debug     Build, launch QEMU with GDB stub, attach GDB"
	@echo "  make test      Run integration tests headlessly"
	@echo "  make clean     Remove build/  directory"
	@echo "  make iso       Create bootable GRUB ISO"
	@echo "  make dump      Disassemble kernel ELF"
	@echo "  make info      Show kernel section sizes"
	@echo "  make setup     Verify build dependencies"
	@echo "  make docker-build  Build dev container"
	@echo "  make docker-run    Run interactive dev container"
	@echo ""
	@echo "Variables:"
	@echo "  DEBUG=1        Enable debug/trace logging"
	@echo "  CROSS=...      Cross-compiler prefix (default: x86_64-elf)"
