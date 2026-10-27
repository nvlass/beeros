/* irq.h — board interrupt interface used by kernel/mem_natives.c */
#ifndef IRQ_H
#define IRQ_H

#include "gic.h"

static inline void irq_enable(int irq, int priority) { gic_enable(irq, priority); }

#endif
