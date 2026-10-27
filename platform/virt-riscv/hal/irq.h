/* irq.h — board interrupt interface used by kernel/mem_natives.c */
#ifndef IRQ_H
#define IRQ_H

#include "plic.h"

static inline void irq_enable(int irq, int priority) { plic_enable(irq, priority); }

#endif
