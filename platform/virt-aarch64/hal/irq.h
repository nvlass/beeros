/* irq.h — board interrupt interface used by kernel/mem_natives.c.
 * No interrupt controller driver yet (GIC): enabling is a no-op. */
#ifndef IRQ_H
#define IRQ_H

static inline void irq_enable(int irq, int priority) { (void)irq; (void)priority; }

#endif
