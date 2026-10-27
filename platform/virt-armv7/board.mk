CROSS       = arm-none-eabi
ARCH_CFLAGS = -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard -marm
QEMU        = qemu-system-arm
QEMU_FLAGS  = -M virt -cpu cortex-a7 -m 256M -nographic -serial mon:stdio \
              -global virtio-mmio.force-legacy=false
HAL_SRCS    = uart.c timer.c gic.c exceptions.c
