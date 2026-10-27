#!/usr/bin/env bash
# setup-toolchain.sh — one-time toolchain setup for beeros development
#
# Installs:
#   riscv64-elf-gcc   cross compiler (Homebrew)
#   qemu              system emulator (Homebrew)
#   picolibc          bare-metal C library, built from source → /opt/picolibc-rv64
#
# Run once per machine, then just use `make BOARD=virt-riscv`.
# Safe to re-run: checks what's already installed before doing work.
#
#   scripts/setup-toolchain.sh armv7
# instead installs arm-none-eabi-gcc and a picolibc for Cortex-A7 only
# (hard float, NEON) → $(brew --prefix)/picolibc-armv7 (~3 MB, ~20 s build).
#
# For AArch64 support you also need the ARM toolchain:
#   brew install --cask gcc-arm-embedded   # aarch64-none-elf-gcc

set -euo pipefail

PICOLIBC_PREFIX="${PICOLIBC_PREFIX:-$(brew --prefix)/picolibc-rv64}"
PICOLIBC_REPO="https://github.com/picolibc/picolibc"
BUILD_DIR="$(mktemp -d)/picolibc-build"

info()  { echo "  [setup] $*"; }
ok()    { echo "  [setup] ✓ $*"; }
die()   { echo "  [setup] ERROR: $*" >&2; exit 1; }

# ── ARMv7 (Cortex-A7): virt-armv7, Spreadtrum/Allwinner phones ────────
if [ "${1:-}" = "armv7" ]; then
    ARM_PREFIX="${PICOLIBC_PREFIX_ARMV7:-$(brew --prefix)/picolibc-armv7}"
    brew list arm-none-eabi-gcc &>/dev/null || brew install arm-none-eabi-gcc
    for f in meson ninja git; do brew list "$f" &>/dev/null || brew install "$f"; done
    if [ -f "$(arm-none-eabi-gcc --print-file-name=picolibc.specs)" ]; then
        ok "picolibc for armv7 already installed"
        exit 0
    fi
    git clone --depth=1 "${PICOLIBC_REPO}" "${BUILD_DIR}/src"
    ARM_FLAGS="'-mcpu=cortex-a7', '-mfpu=neon-vfpv4', '-mfloat-abi=hard'"
    cat > "${BUILD_DIR}/cross-armv7.txt" <<EOF
[binaries]
c = ['arm-none-eabi-gcc', '-nostdlib', ${ARM_FLAGS}]
cpp = ['arm-none-eabi-g++', '-nostdlib', ${ARM_FLAGS}]
ar = 'arm-none-eabi-ar'
as = 'arm-none-eabi-as'
nm = 'arm-none-eabi-nm'
strip = 'arm-none-eabi-strip'

[host_machine]
system = 'none'
cpu_family = 'arm'
cpu = 'arm'
endian = 'little'

[properties]
skip_sanity_check = true
EOF
    meson setup "${BUILD_DIR}/build" "${BUILD_DIR}/src" \
        --cross-file "${BUILD_DIR}/cross-armv7.txt" --prefix="${ARM_PREFIX}" \
        --buildtype=release -Dmultilib=false -Dtests=false -Dpicocrt=false -Dsemihost=false
    ninja -C "${BUILD_DIR}/build" install
    rm -rf "${BUILD_DIR}"
    ok "picolibc for armv7 installed at ${ARM_PREFIX} (specs in arm-none-eabi-gcc's dir)"
    exit 0
fi

# ── 1. Homebrew tools ──────────────────────────────────────────────────
info "Checking Homebrew packages..."

need_brew() {
    brew list "$1" &>/dev/null || brew install "$1"
}

need_brew riscv64-elf-gcc
need_brew qemu
need_brew meson
need_brew ninja
need_brew python3
need_brew git
ok "Homebrew packages present"

# picolibc's cross-file expects riscv64-unknown-elf-* names;
# Homebrew's split formula uses riscv64-elf-* — bridge the gap with symlinks.
info "Ensuring riscv64-unknown-elf-* symlinks..."
BREW_BIN=/opt/homebrew/bin
for tool in gcc g++ cpp objcopy objdump ar nm ranlib strip; do
  src="${BREW_BIN}/riscv64-elf-${tool}"
  dst="${BREW_BIN}/riscv64-unknown-elf-${tool}"
  [ -f "$src" ] && [ ! -e "$dst" ] && ln -sf "$src" "$dst"
done
ok "riscv64-unknown-elf-gcc → riscv64-elf-gcc"

# ── 2. picolibc ───────────────────────────────────────────────────────
if [ -f "${PICOLIBC_PREFIX}/lib/picolibc.specs" ]; then
    ok "picolibc already installed at ${PICOLIBC_PREFIX}"
    echo ""
    echo "  All done. Build beeros with:"
    echo "    make BOARD=virt-riscv"
    echo "    make run  BOARD=virt-riscv"
    exit 0
fi

info "Building picolibc → ${PICOLIBC_PREFIX}"
info "This takes about 10 minutes on first run."
echo ""

# Check we can write to the prefix (or will need sudo)
mkdir -p "${PICOLIBC_PREFIX}"

info "Cloning picolibc..."
git clone --depth=1 "${PICOLIBC_REPO}" "${BUILD_DIR}/src"

info "Configuring (rv64gc / lp64d)..."
mkdir -p "${BUILD_DIR}/build"
cd "${BUILD_DIR}/build"

# do-riscv-configure builds a multilib picolibc for all standard RISC-V ABIs.
# We set the prefix and disable tests to keep the build fast.
bash "${BUILD_DIR}/src/scripts/do-riscv-configure" \
    --prefix="${PICOLIBC_PREFIX}" \
    -Dtests=false

info "Building..."
ninja -j"$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

info "Installing to ${PICOLIBC_PREFIX}..."
ninja install

cd /
rm -rf "${BUILD_DIR}"

echo ""
ok "picolibc installed at ${PICOLIBC_PREFIX}"
echo ""
echo "  All done. Build beeros with:"
echo "    make BOARD=virt-riscv"
echo "    make run  BOARD=virt-riscv"
