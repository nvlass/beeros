CROSS       = aarch64-none-elf
ARCH_CFLAGS = -mcpu=cortex-a53
QEMU        = qemu-system-aarch64
QEMU_MACHINE = -M virt -cpu cortex-a53 -m 256M
QEMU_FLAGS  = $(QEMU_MACHINE) -nographic -serial mon:stdio
HAL_SRCS    = uart.c timer.c
