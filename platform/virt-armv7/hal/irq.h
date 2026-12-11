/* irq.h — board interrupt interface used by kernel/mem_natives.c and
 * kernel/reactor.c */
#ifndef IRQ_H
#define IRQ_H

#include "gic.h"

static inline void irq_enable(int irq, int priority) { gic_enable(irq, priority); }
/* Hold interrupt irq off / let it through again (its enable bit) */
static inline void irq_mask(int irq)   { if (irq >= 0 && irq < GIC_MAX_IRQ) GICD_ICENABLER(irq) = 1u << (irq % 32); }
static inline void irq_unmask(int irq) { if (irq >= 0 && irq < GIC_MAX_IRQ) GICD_ISENABLER(irq) = 1u << (irq % 32); }

/* Mask IRQs (CPSR.I), returning the previous state for irq_restore */
static inline unsigned long irq_save(void) {
    unsigned long s;
    __asm__ volatile("mrs %0, cpsr; cpsid i" : "=r"(s) :: "memory");
    return !(s & (1 << 7));
}

static inline void irq_restore(unsigned long s) {
    if (s) __asm__ volatile("cpsie i" ::: "memory");
}

/* Sleep until an interrupt is pending, even with IRQs masked */
static inline void cpu_wait(void) { __asm__ volatile("dsb; wfi" ::: "memory"); }

#endif
