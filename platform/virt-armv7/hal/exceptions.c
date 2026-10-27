/* exceptions.c — fatal exception report for ARMv7, called from start.S's
 * vectors. No interrupts are taken yet (CPSR.I stays set): an IRQ arriving
 * here is a bug too. */

#include <stdint.h>

#include "uart.h"

static const char* const names[] = {
    "reset", "undefined instruction", "svc", "prefetch abort",
    "data abort", "?", "irq", "fiq",
};

static void put_hex(uint32_t v) {
    for (int i = 28; i >= 0; i -= 4) uart_putc("0123456789abcdef"[(v >> i) & 0xF]);
}

void exception_fatal(uint32_t kind, uint32_t lr, uint32_t spsr) {
    uint32_t dfsr, dfar, ifsr, ifar;
    __asm__ volatile("mrc p15, 0, %0, c5, c0, 0" : "=r"(dfsr));
    __asm__ volatile("mrc p15, 0, %0, c6, c0, 0" : "=r"(dfar));
    __asm__ volatile("mrc p15, 0, %0, c5, c0, 1" : "=r"(ifsr));
    __asm__ volatile("mrc p15, 0, %0, c6, c0, 2" : "=r"(ifar));
    uart_puts("\r\n[beeros] fatal exception: ");
    uart_puts(kind < 8 ? names[kind] : "?");
    uart_puts(" lr=0x"); put_hex(lr);
    uart_puts(" spsr=0x"); put_hex(spsr);
    if (kind == 4) { uart_puts(" dfar=0x"); put_hex(dfar); uart_puts(" dfsr=0x"); put_hex(dfsr); }
    if (kind == 3) { uart_puts(" ifar=0x"); put_hex(ifar); uart_puts(" ifsr=0x"); put_hex(ifsr); }
    uart_puts("\r\n");
    for (;;) __asm__ volatile("wfi");
}
