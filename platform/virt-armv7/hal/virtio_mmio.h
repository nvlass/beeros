#ifndef VIRTIO_MMIO_BOARD_H
#define VIRTIO_MMIO_BOARD_H

/* QEMU virt (arm): 32 virtio-mmio transports, GIC SPIs 16..47.
 * QEMU fills them from the highest slot down. */
#define VIRTIO_MMIO_BASE    0x0a000000UL
#define VIRTIO_MMIO_STRIDE  0x200UL
#define VIRTIO_MMIO_SLOTS   32
#define VIRTIO_MMIO_IRQ0    48    /* slot k: SPI 16+k, GIC ID 48+k */

#endif
