#ifndef TIMER_H
#define TIMER_H

#include <stdint.h>

uint64_t timer_read_us(void);  /* microseconds since boot */

/* One-shot timer interrupt us from now (replaces an armed one); its
 * handler, or the waker, disarms it. */
void timer_arm_us(uint64_t us);
void timer_disarm(void);

#endif
