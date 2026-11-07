/* timer.c — rdtime and the CLINT timer for qemu-system-riscv64 -M virt
 *
 * The virt machine's timebase runs at 10 MHz (QEMU default).
 * rdtime is an unprivileged CSR read — no M-mode setup required.
 * The CLINT's mtimecmp (hart 0) raises the machine timer interrupt
 * (mcause 7) once mtime reaches it; kernel/reactor.c arms it to end an
 * idle wfi at the scheduler's next timer.
 */

#include "timer.h"

#define CLINT_MTIMECMP (*(volatile uint64_t*)0x02004000UL)
#define MIE_MTIE       (1 << 7)

uint64_t timer_read_us(void) {
    uint64_t t;
    __asm__ volatile("rdtime %0" : "=r"(t));
    return t / 10;  /* 10 MHz → microseconds */
}

void timer_arm_us(uint64_t us) {
    uint64_t t;
    __asm__ volatile("rdtime %0" : "=r"(t));
    CLINT_MTIMECMP = t + us * 10;
    __asm__ volatile("csrs mie, %0" :: "r"(MIE_MTIE) : "memory");
}

void timer_disarm(void) {
    __asm__ volatile("csrc mie, %0" :: "r"(MIE_MTIE) : "memory");
    CLINT_MTIMECMP = ~0ULL;
}
