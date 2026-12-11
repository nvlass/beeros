/* irq.h — board interrupt interface used by kernel/mem_natives.c and
 * kernel/reactor.c. No interrupt controller driver yet (GIC): enabling is
 * a no-op, and so is cpu_wait (nothing would wake a wfi), so the idle wait
 * spins. */
#ifndef IRQ_H
#define IRQ_H

#define IRQ_CONTROLLER 0   /* beer.mem/irqs? false: drivers poll */

static inline void irq_enable(int irq, int priority) { (void)irq; (void)priority; }
static inline void irq_mask(int irq) { (void)irq; }
static inline void irq_unmask(int irq) { (void)irq; }
static inline unsigned long irq_save(void) { return 0; }
static inline void irq_restore(unsigned long s) { (void)s; }
static inline void cpu_wait(void) {}

#endif
