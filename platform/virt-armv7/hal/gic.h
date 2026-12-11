/* gic.h — ARM GICv2 for QEMU virt (arm)
 *
 * Distributor 0x08000000, CPU interface 0x08010000. Interrupt IDs: SGIs
 * 0-15, PPIs 16-31 (the physical timer = 30), SPIs from 32 (PL011 = 33,
 * virtio-mmio slot n = 48+n).
 *
 * Interrupt flow:
 *   irq_enable(id, priority)   — enable the source, routed to CPU 0
 *   <device raises IRQ>        — start.S's IRQ vector saves the caller-saved
 *                                state and calls gic_irq_dispatch()
 *   gic_irq_dispatch()         — acknowledge, console input / mem_irq_raise,
 *                                end of interrupt
 */

#ifndef GIC_H
#define GIC_H

#include <stdint.h>

#define GICD_BASE 0x08000000UL
#define GICC_BASE 0x08010000UL

#define GICD_CTLR          (*(volatile uint32_t*)(GICD_BASE + 0x000))
#define GICD_ISENABLER(n)  (*(volatile uint32_t*)(GICD_BASE + 0x100 + ((n) / 32) * 4))
#define GICD_ICENABLER(n)  (*(volatile uint32_t*)(GICD_BASE + 0x180 + ((n) / 32) * 4))
#define GICD_IPRIORITYR(n) (*(volatile uint8_t *)(GICD_BASE + 0x400 + (n)))
#define GICD_ITARGETSR(n)  (*(volatile uint8_t *)(GICD_BASE + 0x800 + (n)))

#define GICC_CTLR  (*(volatile uint32_t*)(GICC_BASE + 0x000))
#define GICC_PMR   (*(volatile uint32_t*)(GICC_BASE + 0x004))
#define GICC_IAR   (*(volatile uint32_t*)(GICC_BASE + 0x00C))
#define GICC_EOIR  (*(volatile uint32_t*)(GICC_BASE + 0x010))

#define GIC_MAX_IRQ 1020
#define TIMER_IRQ   30          /* EL1 physical timer PPI (hal/timer.c) */

/* Distributor and CPU interface on, all priorities let through. Called by
 * start.S before it unmasks IRQs. */
void gic_init(void);

/* Enable interrupt id at priority 1-7 (higher is more urgent, as on the
 * PLIC); for SPIs, routed to CPU 0. */
void gic_enable(int id, int priority);

void gic_irq_dispatch(void);

#endif
