# NovOS Development Container
# Provides: x86_64-elf cross-compiler, NASM, QEMU, GDB, and all build tools.
#
# Build:  docker build -t novos-dev toolchain/
# Run:    docker run --rm -it -v $(pwd):/novos novos-dev
# Or use: make docker-run

FROM ubuntu:24.04

ARG BINUTILS_VERSION=2.42
ARG GCC_VERSION=13.2.0
ARG TARGET=x86_64-elf
ARG PREFIX=/usr/local/cross
ARG JOBS=4

ENV DEBIAN_FRONTEND=noninteractive
ENV PATH="${PREFIX}/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"

# ── System packages ───────────────────────────────────────────────────────────
RUN apt-get update && apt-get install -y --no-install-recommends \
    # Build tools
    build-essential bison flex texinfo wget tar \
    # GCC dependencies
    libgmp3-dev libmpc-dev libmpfr-dev \
    # Assembler + linker
    nasm \
    # Emulator + debugger
    qemu-system-x86 gdb \
    # Utilities
    xorriso mtools grub-pc-bin grub-common \
    python3 python3-pip \
    git curl ca-certificates \
    # Editor (minimal, for container use)
    vim \
    && rm -rf /var/lib/apt/lists/*

# ── Build cross-compiler ─────────────────────────────────────────────────────
WORKDIR /build

# binutils
RUN wget -q "https://ftp.gnu.org/gnu/binutils/binutils-${BINUTILS_VERSION}.tar.xz" \
    && tar -xf "binutils-${BINUTILS_VERSION}.tar.xz" \
    && mkdir binutils-build && cd binutils-build \
    && "../binutils-${BINUTILS_VERSION}/configure" \
        --target="${TARGET}" --prefix="${PREFIX}" \
        --with-sysroot --disable-nls --disable-werror --quiet \
    && make -j"${JOBS}" --quiet \
    && make install --quiet \
    && cd / && rm -rf /build/binutils*

# GCC (C and C++ only, no headers — freestanding)
RUN wget -q "https://ftp.gnu.org/gnu/gcc/gcc-${GCC_VERSION}/gcc-${GCC_VERSION}.tar.xz" \
    && tar -xf "gcc-${GCC_VERSION}.tar.xz" \
    && mkdir gcc-build && cd gcc-build \
    && "../gcc-${GCC_VERSION}/configure" \
        --target="${TARGET}" --prefix="${PREFIX}" \
        --disable-nls --enable-languages=c,c++ --without-headers --quiet \
    && make -j"${JOBS}" --quiet all-gcc \
    && make -j"${JOBS}" --quiet all-target-libgcc \
    && make install-gcc --quiet \
    && make install-target-libgcc --quiet \
    && cd / && rm -rf /build/gcc*

RUN rm -rf /build

# ── Verify ────────────────────────────────────────────────────────────────────
RUN x86_64-elf-gcc --version && nasm --version && qemu-system-x86_64 --version

# ── Workspace ─────────────────────────────────────────────────────────────────
WORKDIR /novos

# Default: drop into a shell with the build environment ready
CMD ["/bin/bash"]
