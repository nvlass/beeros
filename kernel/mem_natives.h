#ifndef MEM_NATIVES_H
#define MEM_NATIVES_H

#include <stdint.h>

/* Register the beer.mem namespace and its 16 native primitives. */
void mem_register_natives(void);

/* Compile and run the embedded lib/mem.beer source (rmw32!, poll-set/clear32,
 * irq-listen!, and named MMIO address constants). */
void mem_load_library(void);

/* Called by the board's interrupt handler for a claimed IRQ: sets its
 * irq_pending flag, which irq-wait! / irq-pending? consume. */
void mem_irq_raise(uint32_t irq);

#endif /* MEM_NATIVES_H */
