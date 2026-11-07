/* timer.c — ARM Generic Timer for qemu-system-arm -M virt
 *
 * CNTPCT: 64-bit physical counter (mrrc p15, 0, c14), readable from PL1.
 * CNTFRQ: its frequency in Hz (62.5 MHz on QEMU virt; set by firmware on
 * real boards).
 * The EL1 physical timer (CNTP_TVAL/CNTP_CTL) raises PPI 30 when it
 * expires; kernel/reactor.c arms it to end an idle wfi at the scheduler's
 * next timer.
 */

#include "timer.h"
#include "gic.h"

uint64_t timer_read_us(void) {
    uint32_t lo, hi, freq;
    __asm__ volatile("isb; mrrc p15, 0, %0, %1, c14" : "=r"(lo), "=r"(hi));
    __asm__ volatile("mrc p15, 0, %0, c14, c0, 0" : "=r"(freq));
    return (((uint64_t)hi << 32) | lo) / (freq / 1000000U);
}

void timer_arm_us(uint64_t us) {
    static int enabled;
    if (!enabled) { gic_enable(TIMER_IRQ, 1); enabled = 1; }
    uint32_t freq;
    __asm__ volatile("mrc p15, 0, %0, c14, c0, 0" : "=r"(freq));
    uint64_t ticks = us * (freq / 1000000U);
    if (ticks > 0x7FFFFFFF) ticks = 0x7FFFFFFF;   /* TVAL is signed 32-bit: ~34 s */
    __asm__ volatile("mcr p15, 0, %0, c14, c2, 0" :: "r"((uint32_t)ticks));   /* CNTP_TVAL */
    __asm__ volatile("mcr p15, 0, %0, c14, c2, 1; isb" :: "r"(1));            /* CNTP_CTL: enable */
}

void timer_disarm(void) {
    __asm__ volatile("mcr p15, 0, %0, c14, c2, 1; isb" :: "r"(0));
}
