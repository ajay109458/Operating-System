#!/usr/bin/env bash
# Build a bootable GRUB ISO for NovOS.
# Requires: grub-mkrescue, xorriso
# Usage: ./scripts/build-iso.sh

set -euo pipefail

BUILD_DIR="build"
ISO_ROOT="${BUILD_DIR}/iso"
KERNEL_ELF="${BUILD_DIR}/kernel/novos.elf"
OUTPUT_ISO="${BUILD_DIR}/novos.iso"

if [[ ! -f "$KERNEL_ELF" ]]; then
    echo "Kernel ELF not found: $KERNEL_ELF"
    echo "Run 'make' first."
    exit 1
fi

for tool in grub-mkrescue xorriso; do
    if ! command -v "$tool" &>/dev/null; then
        echo "Required tool not found: $tool"
        echo "Install: apt install grub-pc-bin grub-common xorriso"
        exit 1
    fi
done

echo "Building bootable ISO..."
mkdir -p "${ISO_ROOT}/boot/grub"

# Copy kernel
cp "$KERNEL_ELF" "${ISO_ROOT}/boot/novos.elf"

# Write GRUB configuration
cat > "${ISO_ROOT}/boot/grub/grub.cfg" << 'EOF'
set timeout=3
set default=0

menuentry "NovOS" {
    multiboot2 /boot/novos.elf
    boot
}

menuentry "NovOS (debug serial)" {
    multiboot2 /boot/novos.elf debug=1
    boot
}
EOF

grub-mkrescue -o "$OUTPUT_ISO" "$ISO_ROOT" 2>/dev/null

echo "ISO ready: $OUTPUT_ISO ($(du -h $OUTPUT_ISO | cut -f1))"
echo ""
echo "Boot with:"
echo "  qemu-system-x86_64 -cdrom $OUTPUT_ISO -m 512M -serial stdio"
