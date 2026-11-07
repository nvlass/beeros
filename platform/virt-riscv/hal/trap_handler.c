/* trap_handler.c — M-mode trap handler for RISC-V virt, called from trap.S
 *
 * An exception halts with a report; an external interrupt is claimed from
 * the PLIC and handed to the kernel (console input, or mem_irq_raise for
 * beer.mem/irq-wait!); the machine timer interrupt only ends a wfi
 * (kernel/reactor.c), so it is disarmed.
 */

#include <stdint.h>

#include "uart.h"
#include "plic.h"
#include "timer.h"
#include "mem_natives.h"

/* Saved by trap.S: x1-x31, then mepc and mcause */
extern uint64_t g_trap_frame[33];

static void put_hex(uint64_t v) {
    for (int i = 60; i >= 0; i -= 4) uart_putc("0123456789abcdef"[(v >> i) & 0xF]);
}

void trap_handler(void) {
    uint64_t mcause = g_trap_frame[32];
    if (!(mcause >> 63)) {
        /* An exception: returning would re-run the faulting instruction */
        uart_puts("\r\n[beeros] fatal trap: mcause=0x"); put_hex(mcause);
        uart_puts(" mepc=0x"); put_hex(g_trap_frame[31]);
        uint64_t mtval;
        __asm__ volatile("csrr %0, mtval" : "=r"(mtval));
        uart_puts(" mtval=0x"); put_hex(mtval);
        uart_puts(" ra=0x"); put_hex(g_trap_frame[0]);
        uart_puts("\r\n");
        for (;;) __asm__ volatile("wfi");
    }
    if ((mcause & 0xFF) == 7) {           /* machine timer */
        timer_disarm();
        return;
    }
    uint32_t irq = plic_claim();
    if (irq == UART_IRQ) uart_rx_isr();   /* console input: kernel/console.c */
    if (irq > 0) {
        mem_irq_raise(irq);
        plic_complete(irq);
    }
}
