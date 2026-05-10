#!/usr/bin/env bash
# Launch NovOS in QEMU.
# Usage: ./scripts/run-qemu.sh [--memory 512M] [--log]

set -euo pipefail

DISK_IMG="${DISK_IMG:-build/novos.img}"
MEMORY="${MEMORY:-512M}"
ENABLE_LOG=0

while [[ $# -gt 0 ]]; do
    case $1 in
        --memory) MEMORY="$2"; shift 2 ;;
        --log)    ENABLE_LOG=1; shift ;;
        *)        echo "Unknown option: $1"; exit 1 ;;
    esac
done

if [[ ! -f "$DISK_IMG" ]]; then
    echo "Disk image not found: $DISK_IMG"
    echo "Run 'make' first to build NovOS."
    exit 1
fi

QEMU_FLAGS=(
    -drive "format=raw,file=${DISK_IMG},index=0,media=disk"
    -m "$MEMORY"
    -serial stdio
    -no-reboot
    -no-shutdown
    -name "NovOS"
)

if [[ $ENABLE_LOG -eq 1 ]]; then
    QEMU_FLAGS+=(-d int,cpu_reset -D build/qemu.log)
    echo "QEMU interrupt log → build/qemu.log"
fi

echo "Launching NovOS ($MEMORY RAM)... Ctrl+A X to exit."
exec qemu-system-x86_64 "${QEMU_FLAGS[@]}"
