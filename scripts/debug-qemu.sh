#!/usr/bin/env bash
# Launch NovOS in QEMU with GDB remote stub, then attach GDB.
# Usage: ./scripts/debug-qemu.sh

set -euo pipefail

DISK_IMG="${DISK_IMG:-build/novos.img}"
KERNEL_ELF="${KERNEL_ELF:-build/kernel/novos.elf}"
GDB_PORT=1234
MEMORY="512M"

if [[ ! -f "$DISK_IMG" ]]; then
    echo "Disk image not found: $DISK_IMG"
    echo "Run 'make' first."
    exit 1
fi

if [[ ! -f "$KERNEL_ELF" ]]; then
    echo "Kernel ELF not found: $KERNEL_ELF"
    echo "Run 'make' first."
    exit 1
fi

echo "Starting QEMU with GDB stub on port ${GDB_PORT}..."
echo "QEMU is paused at startup — GDB will issue 'continue'."
echo ""

# Launch QEMU in the background
qemu-system-x86_64 \
    -drive "format=raw,file=${DISK_IMG},index=0,media=disk" \
    -m "$MEMORY"                    \
    -serial stdio                   \
    -no-reboot                      \
    -no-shutdown                    \
    -s                              \
    -S                              \
    -d int,cpu_reset                \
    -D build/qemu-debug.log &

QEMU_PID=$!
echo "QEMU PID: $QEMU_PID"
echo "Interrupt log: build/qemu-debug.log"
echo ""
sleep 0.5

# Attach GDB
gdb \
    -x tools/gdb-scripts/gdbinit \
    "$KERNEL_ELF"

# Kill QEMU when GDB exits
kill "$QEMU_PID" 2>/dev/null || true
