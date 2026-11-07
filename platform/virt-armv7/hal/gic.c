#include "gic.h"
#include "uart.h"
#include "mem_natives.h"
#include "timer.h"

void gic_init(void) {
    GICD_CTLR = 1;
    GICC_PMR  = 0xFF;
    GICC_CTLR = 1;
}

void gic_enable(int id, int priority) {
    if (id < 0 || id >= GIC_MAX_IRQ) return;
    if (priority < 1) priority = 1;
    if (priority > 7) priority = 7;
    GICD_IPRIORITYR(id) = (uint8_t)((8 - priority) << 5);   /* GIC: lower is more urgent */
    if (id >= 32) GICD_ITARGETSR(id) = 0x01;
    GICD_ISENABLER(id) = 1u << (id % 32);
}

void gic_irq_dispatch(void) {
    uint32_t iar = GICC_IAR;
    uint32_t id  = iar & 0x3FF;
    if (id >= GIC_MAX_IRQ) return;        /* spurious: no EOI */
    if (id == UART_IRQ) uart_rx_isr();    /* console input: kernel/console.c */
    if (id == TIMER_IRQ) timer_disarm();  /* it only ends a wfi: kernel/reactor.c */
    else mem_irq_raise(id);
    GICC_EOIR = iar;
}
