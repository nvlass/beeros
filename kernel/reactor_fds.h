/* reactor_fds.h — the "fds" beeros natives park tasks on (kernel/reactor.c) */
#ifndef REACTOR_FDS_H
#define REACTOR_FDS_H

/* Below are the capture streams' fds (kernel/console.c), never parked on */
#define REACTOR_IRQ_FD0   32
#define REACTOR_IRQ_FD(n) (REACTOR_IRQ_FD0 + (n))

#endif
