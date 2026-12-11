/* irq.h — board interrupt interface used by kernel/mem_natives.c and
 * kernel/reactor.c */
#ifndef IRQ_H
#define IRQ_H

#include "plic.h"

static inline void irq_enable(int irq, int priority) { plic_enable(irq, priority); }
static inline void irq_mask(int irq)   { plic_mask(irq); }
static inline void irq_unmask(int irq) { plic_unmask(irq); }

/* Mask interrupts (mstatus.MIE), returning the previous state for irq_restore */
static inline unsigned long irq_save(void) {
    unsigned long s;
    __asm__ volatile("csrrc %0, mstatus, %1" : "=r"(s) : "r"(1 << 3) : "memory");
    return s & (1 << 3);
}

static inline void irq_restore(unsigned long s) {
    if (s) __asm__ volatile("csrs mstatus, %0" :: "r"(1 << 3) : "memory");
}

/* Sleep until an enabled interrupt is pending, even with interrupts masked */
static inline void cpu_wait(void) { __asm__ volatile("wfi" ::: "memory"); }

#endif
