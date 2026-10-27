/* timer.c — ARM Generic Timer for qemu-system-arm -M virt
 *
 * CNTPCT: 64-bit physical counter (mrrc p15, 0, c14), readable from PL1.
 * CNTFRQ: its frequency in Hz (62.5 MHz on QEMU virt; set by firmware on
 * real boards).
 */

#include "timer.h"

uint64_t timer_read_us(void) {
    uint32_t lo, hi, freq;
    __asm__ volatile("isb; mrrc p15, 0, %0, %1, c14" : "=r"(lo), "=r"(hi));
    __asm__ volatile("mrc p15, 0, %0, c14, c0, 0" : "=r"(freq));
    return (((uint64_t)hi << 32) | lo) / (freq / 1000000U);
}
