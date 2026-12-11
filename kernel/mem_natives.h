#ifndef MEM_NATIVES_H
#define MEM_NATIVES_H

#include <stdint.h>

/* Register the beer.mem namespace and its 20 native primitives. */
void mem_register_natives(void);

/* Compile and run the embedded lib/mem.beer source (rmw32!, poll-set/clear32,
 * irq-listen!, and named MMIO address constants). */
void mem_load_library(void);

/* Called by the board's interrupt handler for a claimed IRQ: sets its
 * irq_pending flag, which irq-wait! / irq-pending? consume. */
void mem_irq_raise(uint32_t irq);

/* IRQs mem_irq_raise records: 1 .. MEM_MAX_IRQS-1 */
#define MEM_MAX_IRQS 128

/* Software IRQs (beer.mem/soft-irq): MEM_MAX_IRQS .. MEM_ALL_IRQS-1, set
 * only by tasks (irq-raise!) and kernel code (mem_irq_set), waited on like
 * the others */
#define MEM_SOFT_IRQS 64
#define MEM_ALL_IRQS  (MEM_MAX_IRQS + MEM_SOFT_IRQS)

/* Set a software IRQ's bit, from task context (e.g. a capture stream) */
void mem_irq_set(uint32_t irq);

/* Whether IRQ irq is pending (not consumed); for kernel/reactor.c */
int mem_irq_is_pending(uint32_t irq);

#endif /* MEM_NATIVES_H */
