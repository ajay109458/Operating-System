#!/usr/bin/env bash
# Builds an x86_64-elf cross-compiler (binutils + GCC) from source.
# Run once; takes ~15-30 minutes. Output lands in $PREFIX (default: /usr/local/cross).
#
# Usage:
#   ./toolchain/build-cross-compiler.sh
#   PREFIX=/opt/cross ./toolchain/build-cross-compiler.sh

set -euo pipefail

TARGET=x86_64-elf
PREFIX="${PREFIX:-/usr/local/cross}"
BINUTILS_VERSION="2.42"
GCC_VERSION="13.2.0"
JOBS=$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)

BINUTILS_URL="https://ftp.gnu.org/gnu/binutils/binutils-${BINUTILS_VERSION}.tar.xz"
GCC_URL="https://ftp.gnu.org/gnu/gcc/gcc-${GCC_VERSION}/gcc-${GCC_VERSION}.tar.xz"

BUILD_DIR="$(pwd)/toolchain/build"
SOURCES_DIR="$(pwd)/toolchain/sources"

RED='\033[0;31m'; GREEN='\033[0;32m'; YELLOW='\033[1;33m'; NC='\033[0m'
info()    { echo -e "${GREEN}[INFO]${NC} $*"; }
warn()    { echo -e "${YELLOW}[WARN]${NC} $*"; }
error()   { echo -e "${RED}[ERROR]${NC} $*"; exit 1; }

check_dependencies() {
    info "Checking build dependencies..."
    local missing=()
    for tool in gcc g++ make flex bison libgmp-dev libmpc-dev libmpfr-dev texinfo wget tar; do
        if ! command -v "${tool%%-dev}" &>/dev/null && ! dpkg -l "$tool" &>/dev/null 2>&1; then
            missing+=("$tool")
        fi
    done
    # Simplified check — just warn, don't block
    if command -v apt-get &>/dev/null; then
        info "Installing build dependencies via apt..."
        sudo apt-get update -qq
        sudo apt-get install -y -qq \
            build-essential bison flex libgmp3-dev libmpc-dev libmpfr-dev texinfo wget \
            2>/dev/null || warn "Some packages may already be installed."
    fi
}

download_sources() {
    mkdir -p "$SOURCES_DIR"
    cd "$SOURCES_DIR"

    if [[ ! -f "binutils-${BINUTILS_VERSION}.tar.xz" ]]; then
        info "Downloading binutils ${BINUTILS_VERSION}..."
        wget -q --show-progress "$BINUTILS_URL"
    else
        info "binutils source already downloaded."
    fi

    if [[ ! -f "gcc-${GCC_VERSION}.tar.xz" ]]; then
        info "Downloading GCC ${GCC_VERSION}..."
        wget -q --show-progress "$GCC_URL"
    else
        info "GCC source already downloaded."
    fi

    info "Extracting sources..."
    [[ -d "binutils-${BINUTILS_VERSION}" ]] || tar -xf "binutils-${BINUTILS_VERSION}.tar.xz"
    [[ -d "gcc-${GCC_VERSION}" ]]           || tar -xf "gcc-${GCC_VERSION}.tar.xz"
}

build_binutils() {
    info "Building binutils ${BINUTILS_VERSION} for target ${TARGET}..."
    mkdir -p "${BUILD_DIR}/binutils"
    cd "${BUILD_DIR}/binutils"

    "${SOURCES_DIR}/binutils-${BINUTILS_VERSION}/configure" \
        --target="$TARGET"       \
        --prefix="$PREFIX"       \
        --with-sysroot           \
        --disable-nls            \
        --disable-werror         \
        --quiet

    make -j"$JOBS" --quiet
    sudo make install --quiet
    info "binutils installed to ${PREFIX}."
}

build_gcc() {
    info "Building GCC ${GCC_VERSION} for target ${TARGET}..."
    mkdir -p "${BUILD_DIR}/gcc"
    cd "${BUILD_DIR}/gcc"

    "${SOURCES_DIR}/gcc-${GCC_VERSION}/configure" \
        --target="$TARGET"       \
        --prefix="$PREFIX"       \
        --disable-nls            \
        --enable-languages=c,c++ \
        --without-headers        \
        --quiet

    make -j"$JOBS" --quiet all-gcc
    make -j"$JOBS" --quiet all-target-libgcc
    sudo make install-gcc --quiet
    sudo make install-target-libgcc --quiet
    info "GCC installed to ${PREFIX}."
}

verify() {
    info "Verifying cross-compiler..."
    export PATH="$PREFIX/bin:$PATH"

    if ! command -v "${TARGET}-gcc" &>/dev/null; then
        error "Cross-compiler not found in PATH. Add ${PREFIX}/bin to your PATH."
    fi

    VERSION=$("${TARGET}-gcc" --version | head -1)
    info "Cross-compiler ready: ${VERSION}"

    # Smoke-test: compile a minimal freestanding C file
    echo 'void _start(void) { __asm__ volatile("hlt"); }' > /tmp/test_cross.c
    "${TARGET}-gcc" -ffreestanding -nostdlib -o /tmp/test_cross.o /tmp/test_cross.c && \
        info "Smoke test PASSED." || error "Smoke test FAILED."
    rm -f /tmp/test_cross.c /tmp/test_cross.o
}

print_next_steps() {
    echo ""
    echo "================================================================"
    echo "  Cross-compiler ready!"
    echo "  Add to your shell profile:"
    echo "    export PATH=\"${PREFIX}/bin:\$PATH\""
    echo ""
    echo "  Then build NovOS:"
    echo "    make"
    echo "    make run"
    echo "================================================================"
}

main() {
    info "NovOS Cross-Compiler Builder"
    info "Target:  ${TARGET}"
    info "Prefix:  ${PREFIX}"
    info "Jobs:    ${JOBS}"
    echo ""

    check_dependencies
    download_sources
    build_binutils
    build_gcc
    verify
    print_next_steps
}

main "$@"
