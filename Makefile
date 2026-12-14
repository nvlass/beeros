# beeros Makefile
# Cross-compile Beerlang for bare-metal targets via picolibc.
#
# One-time setup (macOS):
#   scripts/setup-toolchain.sh
#
# Usage:
#   make BOARD=virt-riscv          build for RISC-V QEMU
#   make BOARD=virt-aarch64        build for AArch64 QEMU
#   make run  BOARD=<name>         launch in QEMU
#   make clean
#
# Override picolibc location if you installed elsewhere:
#   make BOARD=virt-riscv PICOLIBC_PREFIX=/my/picolibc

.DEFAULT_GOAL := all

BOARD ?= $(error Please set BOARD=<name> — e.g. make BOARD=virt-riscv)

# ── toolchain ──────────────────────────────────────────────────────────
-include platform/$(BOARD)/board.mk

CROSS       ?= riscv64-elf
ARCH_CFLAGS ?= -march=rv64gc -mabi=lp64d
QEMU        ?= qemu-system-riscv64
QEMU_MACHINE ?= -M virt -m 256M -bios none
QEMU_FLAGS  ?= $(QEMU_MACHINE) -nographic -serial mon:stdio

CC_PREFIX ?=
CC      = $(CC_PREFIX)$(CROSS)-gcc
AS      = $(CC_PREFIX)$(CROSS)-gcc
LD      = $(CC_PREFIX)$(CROSS)-gcc
OBJCOPY = $(CC_PREFIX)$(CROSS)-objcopy
OBJDUMP = $(CC_PREFIX)$(CROSS)-objdump

# ── picolibc ───────────────────────────────────────────────────────────
# picolibc.specs is installed into GCC's own specs directory by setup-toolchain.sh,
# so --specs=picolibc.specs works without any path. We just check GCC can find it.
_check_picolibc:
	@$(CC) --print-file-name=picolibc.specs | grep -q picolibc.specs || { \
	  echo ""; \
	  echo "  picolibc not found. Run:  scripts/setup-toolchain.sh"; \
	  echo ""; \
	  exit 1; }

# ── beerlang submodule ─────────────────────────────────────────────────
BEER_ROOT := beerlang

$(BEER_ROOT)/include/beerlang.h:
	git submodule update --init $(BEER_ROOT)

# beerlang's own source list and feature switches (docs/EMBEDDING.md
# there): tasks park on IRQs through kernel/reactor.c (the embedder's
# reactor.h), whose idle wait is wfi; no sockets or subprocesses
BEER_PLATFORM := embedder
include $(BEER_ROOT)/beerlang.mk

# ── platform + kernel sources ──────────────────────────────────────────
PLATFORM_DIR  = platform/$(BOARD)

# HAL_SRCS: the board's files in hal/, from its board.mk
PLATFORM_SRCS = $(PLATFORM_DIR)/boot/start.S $(addprefix $(PLATFORM_DIR)/hal/,$(HAL_SRCS))

KERNEL_SRCS = \
	kernel/repl_uart.c \
	kernel/syscall_stubs.c \
	kernel/malloc.c \
	kernel/libgcc_shim.c \
	kernel/blob_loader.c \
	kernel/mem_natives.c \
	kernel/virtio_blk.c \
	kernel/blk_natives.c \
	kernel/net_natives.c \
	kernel/beer_libs.c \
	kernel/console.c \
	kernel/reactor.c

# GFX_SRCS: the board's framebuffer driver (gfx_init_ramfb); QEMU's ramfb
# by default, which needs the board's hal/fw_cfg.h
GFX_SRCS ?= kernel/gfx_ramfb.c
ifdef BEEROS_GFX
KERNEL_SRCS   += kernel/gfx.c kernel/gfx_natives.c $(GFX_SRCS)
endif

ALL_SRCS = $(BEER_SRCS) $(BEER_VENDOR_SRCS) $(PLATFORM_SRCS) $(KERNEL_SRCS)

# ── compiler flags ─────────────────────────────────────────────────────
BOARD_UPPER = $(shell echo $(BOARD) | tr 'a-z-' 'A-Z_')

CFLAGS = \
	$(ARCH_CFLAGS) \
	-O2 -ffreestanding -nostartfiles \
	-ffunction-sections -fdata-sections \
	-Wall -Wextra \
	--specs=picolibc.specs \
	$(BEER_CFLAGS) \
	-I$(PLATFORM_DIR)/hal \
	-Ikernel \
	-D_GNU_SOURCE \
	-D_POSIX_MONOTONIC_CLOCK=200112L \
	-DBEEROS \
	-D_BEEROS_$(BOARD_UPPER) \
	-DBEEROS_BOARD=\"$(BOARD)\" \
	-DLOG_DISABLED \
	$(if $(BEEROS_GFX),-DBEEROS_GFX)

LDFLAGS = \
	-T $(PLATFORM_DIR)/boot/$(BOARD).ld \
	-nostartfiles \
	-Wl,--gc-sections \
	-Wl,--no-warn-rwx-segments \
	-lgcc

# ── build rules ────────────────────────────────────────────────────────
# Separate objects per flag set: -DBEEROS_GFX changes repl_uart.o
BUILD_DIR = build/$(BOARD)$(if $(BEEROS_GFX),-gfx)

OBJS = $(patsubst %.c,$(BUILD_DIR)/%.o,$(filter %.c,$(ALL_SRCS))) \
       $(patsubst %.S,$(BUILD_DIR)/%.o,$(filter %.S,$(ALL_SRCS)))

# ── blob headers for embedded .beer libs ──────────────────────────────────
# lib/foo.beer → kernel/foo_beer_blob.h (array lib_foo_beer)
kernel/%_beer_blob.h: lib/%.beer
	xxd -i $< > $@

# Pure-beerlang libraries loaded by kernel/beer_libs.c, in load order
BEER_LIBS = virtio virtio_blk ext2 fs ustar pkg input virtio_input net virtio_net arp checksum ipv4 icmp udp tcp dns tty lineedit
BEER_LIB_BLOBS = $(patsubst %,kernel/%_beer_blob.h,$(BEER_LIBS))

# Fixed array name: xxd -i would derive it from the submodule path
kernel/core_beer_blob.h: $(BEER_ROOT)/lib/core.beer
	{ echo 'unsigned char core_beer[] = {'; xxd -i < $<; echo '};'; \
	  echo "unsigned int core_beer_len = $$(wc -c < $< | tr -d ' ');"; } > $@

.PHONY: all clean disasm run run-gfx disk disk-present run-disk _check_picolibc

all: _check_picolibc beeros.bin

# ── root filesystem image ─────────────────────────────────────────────────
# rootfs/ (checked in) + pure-beerlang libs from beerlang/lib/beer → ext2.
MKE2FS     ?= $(firstword $(wildcard /opt/homebrew/opt/e2fsprogs/sbin/mke2fs /usr/local/opt/e2fsprogs/sbin/mke2fs) mke2fs)
DEBUGFS    ?= $(firstword $(wildcard /opt/homebrew/opt/e2fsprogs/sbin/debugfs /usr/local/opt/e2fsprogs/sbin/debugfs) debugfs)
DISK_SIZE  ?= 16M
DISK_IMG    = build/disk.img
ROOTFS_STAGE = build/rootfs
ROOTFS_BEERLANG_LIBS = string json json/pure test digest crypto tar hive hive/node hive/wire bench
ROOTFS_DIRS = bin etc lib/beer pkg share/fonts srv tmp var home/beer/src home/beer/projects home/beer/notes

# The image is writable (ext2 writes): running never rebuilds an existing
# one, so what you saved on it stays. `make disk` rebuilds it from rootfs/
# and packages/ when they changed, keeping the old one as disk.img.bak.
disk: $(DISK_IMG)

# For the run targets: build the image only if there is none; say so when
# the sources are newer
disk-present:
	@[ -f $(DISK_IMG) ] || $(MAKE) disk
	@if [ -n "$$(find rootfs packages docs lib -type f -newer $(DISK_IMG) | head -1)" ]; then \
	  echo "note: rootfs/ or packages/ changed since $(DISK_IMG) was built;"; \
	  echo "      'make disk' rebuilds it (the current one is kept as $(DISK_IMG).bak)"; fi

# packages/<name>/ (beer.edn, src/, optional assets/) become /pkg/<name>.tar:
# beer.edn and assets at the top, src's namespaces below it. ustar, without
# macOS's ._ resource files.
PACKAGES = $(notdir $(wildcard packages/*))
PKG_TAR  = COPYFILE_DISABLE=1 tar --format ustar

$(DISK_IMG): Makefile $(shell find rootfs packages docs lib -type f) $(patsubst %,$(BEER_ROOT)/lib/beer/%.beer,$(ROOTFS_BEERLANG_LIBS)) $(BEER_ROOT)/lib/core.beer
	rm -rf $(ROOTFS_STAGE)
	if [ -f $@ ]; then mv $@ $@.bak; fi
	mkdir -p $(addprefix $(ROOTFS_STAGE)/,$(ROOTFS_DIRS))
	cp -R rootfs/. $(ROOTFS_STAGE)/
	for l in $(ROOTFS_BEERLANG_LIBS); do \
	  mkdir -p $(ROOTFS_STAGE)/lib/beer/$$(dirname $$l) && \
	  cp $(BEER_ROOT)/lib/beer/$$l.beer $(ROOTFS_STAGE)/lib/beer/$$l.beer || exit 1; \
	done
	# beer.core is compiled into the kernel; its source is here to read, off the load path
	mkdir -p $(ROOTFS_STAGE)/share/src/beerlang && cp $(BEER_ROOT)/lib/core.beer $(ROOTFS_STAGE)/share/src/beerlang/
	mkdir -p $(ROOTFS_STAGE)/share/doc/guide && cp docs/*.md $(ROOTFS_STAGE)/share/doc/ && cp docs/guide/*.md $(ROOTFS_STAGE)/share/doc/guide/
	cp lib/*.beer $(ROOTFS_STAGE)/lib/beer/
	for p in $(PACKAGES); do \
	  $(PKG_TAR) -cf $(ROOTFS_STAGE)/pkg/$$p.tar -C packages/$$p beer.edn \
	    $$(cd packages/$$p && ls -d assets 2>/dev/null) -C src . || exit 1; \
	done
	$(MKE2FS) -q -t ext2 -L beeros -d $(ROOTFS_STAGE) $@ $(DISK_SIZE)
	DEBUGFS=$(DEBUGFS) scripts/disk-owners.sh $@ $(ROOTFS_STAGE)

# make run-disk: build the rootfs image and boot with it attached
run-disk: disk-present
	$(MAKE) run BOARD=$(BOARD) DISK=$(DISK_IMG)

# DISK=path/to/image.img attaches a raw image as a virtio-blk device
# (the commas go through $(comma): bare ones would split $(if ...)'s arguments)
comma := ,
DISK_FLAGS = $(if $(DISK),-drive file=$(DISK)$(comma)if=none$(comma)format=raw$(comma)id=hd0 -device virtio-blk-device$(comma)drive=hd0)
# Keyboard + mouse for the display window (virtio-input)
INPUT_FLAGS = -device virtio-keyboard-device -device virtio-mouse-device

# NET=1 attaches a virtio-net device on QEMU's user network (slirp: gateway
# 10.0.2.2, DNS 10.0.2.3, guest 10.0.2.15)
NET_FLAGS = $(if $(NET),-netdev user$(comma)id=net0 -device virtio-net-device$(comma)netdev=net0)

run: _check_picolibc beeros.elf
	$(QEMU) $(QEMU_FLAGS) $(DISK_FLAGS) $(NET_FLAGS) -kernel beeros.elf

# run-gfx: opens a display window + REPL on stdio
# Uses -display cocoa on macOS; change to -display gtk on Linux.
DISPLAY_BACKEND ?= cocoa
# run-gfx attaches build/disk.img (built first) unless DISK is given;
# DISK= boots without a disk
run-gfx: DISK ?= $(DISK_IMG)
run-gfx: _check_picolibc kernel/gfx_beer_blob.h $(if $(filter undefined,$(origin DISK)),disk-present)
	$(MAKE) BOARD=$(BOARD) BEEROS_GFX=1
	$(QEMU) $(QEMU_MACHINE) \
	  -device ramfb -display $(DISPLAY_BACKEND) \
	  -serial stdio -global virtio-mmio.force-legacy=false $(DISK_FLAGS) $(INPUT_FLAGS) $(NET_FLAGS) \
	  -kernel beeros.elf

# Each variant links in its own build dir; beeros.elf is a copy of the one
# just built, refreshed every time (a plain and a gfx build would otherwise
# leave whichever is newer)
$(BUILD_DIR)/beeros.elf: $(BEER_ROOT)/include/beerlang.h $(OBJS) $(PLATFORM_DIR)/boot/$(BOARD).ld
	$(LD) $(CFLAGS) -o $@ $(filter-out %.h %.ld,$^) $(LDFLAGS)

beeros.elf: $(BUILD_DIR)/beeros.elf FORCE
	cp $< $@

FORCE:

beeros.bin: beeros.elf
	$(OBJCOPY) -O binary $< $@
	@ls -lh beeros.bin

disasm: beeros.elf
	$(OBJDUMP) -d $< | less

$(BUILD_DIR)/kernel/gfx_natives.o: kernel/gfx_beer_blob.h
$(BUILD_DIR)/kernel/mem_natives.o: kernel/mem_beer_blob.h
$(BUILD_DIR)/kernel/repl_uart.o: kernel/core_beer_blob.h kernel/reload_beer_blob.h
$(BUILD_DIR)/kernel/blk_natives.o: kernel/blk_beer_blob.h
$(BUILD_DIR)/kernel/beer_libs.o: $(BEER_LIB_BLOBS)

# -MMD: each object also depends on the headers it included (a .d file
# next to it), so a beerlang header change rebuilds what uses it;
# otherwise objects keep stale struct layouts
$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR)/%.o: %.S
	@mkdir -p $(dir $@)
	$(AS) $(CFLAGS) -MMD -MP -c $< -o $@

-include $(OBJS:.o=.d)

clean:
	rm -rf build/ beeros.elf beeros.bin kernel/*_beer_blob.h
