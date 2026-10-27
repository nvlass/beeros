CROSS       = riscv64-elf
ARCH_CFLAGS = -march=rv64gc -mabi=lp64d -mcmodel=medany
QEMU        = qemu-system-riscv64
QEMU_MACHINE = -M virt -m 256M -bios none
QEMU_FLAGS  = $(QEMU_MACHINE) -nographic -serial mon:stdio \
              -global virtio-mmio.force-legacy=false
HAL_SRCS    = uart.c timer.c plic.c trap.S trap_handler.c
