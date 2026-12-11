/* reactor.c — beerlang's reactor.h on bare metal (BEER_PLATFORM=embedder)
 *
 * The scheduler parks tasks on "fds" through io_reactor.c and, when no task
 * is ready, waits here for up to the time to its next timer. An fd is an
 * IRQ: REACTOR_IRQ_FD(n) is ready while IRQ n is pending (mem_irq_raise,
 * from the board's interrupt handler). Level-triggered, as reactor.h asks:
 * polling never clears the bit, the woken native consumes it.
 *
 * The wait masks interrupts, checks, and wfi's: an interrupt pending since
 * the check still ends the wfi, and its handler runs on irq_restore. One
 * wfi per call: any interrupt returns (Ctrl-C, the UART, a device), and the
 * scheduler loops. The timer interrupt (hal/timer.c) bounds it.
 */

#include <stdbool.h>
#include <stdlib.h>

#include "reactor.h"
#include "irq.h"
#include "timer.h"
#include "mem_natives.h"
#include "reactor_fds.h"

#define NFDS (REACTOR_IRQ_FD0 + MEM_ALL_IRQS)

struct Reactor {
    bool read[NFDS], write[NFDS];
};

Reactor* reactor_new(void) { return calloc(1, sizeof(Reactor)); }

void reactor_free(Reactor* r) { free(r); }

int reactor_set(Reactor* r, int fd, bool read, bool write) {
    if (fd < 0 || fd >= NFDS) return -1;
    r->read[fd] = read;
    r->write[fd] = write;
    return 0;
}

static bool fd_ready(int fd) {
    return fd >= REACTOR_IRQ_FD0 && mem_irq_is_pending((uint32_t)(fd - REACTOR_IRQ_FD0));
}

static int collect(Reactor* r, ReactorEvent* out, int max) {
    int n = 0;
    for (int fd = REACTOR_IRQ_FD0; fd < NFDS && n < max; fd++) {
        if ((r->read[fd] || r->write[fd]) && fd_ready(fd)) {
            out[n++] = (ReactorEvent){ fd, r->read[fd], r->write[fd] };
        }
    }
    return n;
}

int reactor_poll(Reactor* r, ReactorEvent* out, int max_events, int timeout_ms) {
    unsigned long s = irq_save();
    int n = collect(r, out, max_events);
    if (n == 0 && timeout_ms != 0) {
        if (timeout_ms > 0) timer_arm_us((uint64_t)timeout_ms * 1000);
        cpu_wait();
        timer_disarm();
        n = collect(r, out, max_events);
    }
    irq_restore(s);
    return n;
}
