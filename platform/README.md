# platform/

Board-specific code lives here, one subdirectory per board.

## Directory layout

```
platform/
└── <board-name>/
    ├── board.mk          ← CROSS, ARCH_CFLAGS, QEMU, QEMU_FLAGS, HAL_SRCS
    ├── boot/
    │   ├── start.S       ← entry: stacks, FPU, BSS/TLS, (MMU), call beeros_main()
    │   └── <board>.ld    ← linker script (DDR base address, stack, heap regions)
    └── hal/
        ├── uart.h        ← HAL interface (same for every board)
        ├── uart.c        ← board-specific UART implementation
        ├── timer.h       ← HAL interface
        ├── timer.c       ← board-specific timer (wraps rdtime + freq, one-shot interrupt)
        ├── irq.h         ← irq_enable(irq, prio) for beer.mem/irq-enable!;
        │                   irq_save/irq_restore, cpu_wait for kernel/reactor.c
        ├── fw_cfg.h      ← FW_CFG_BASE, for kernel/gfx_ramfb.c
        └── virtio_mmio.h ← VIRTIO_MMIO_BASE / _STRIDE / _SLOTS
```

Boards: `virt-riscv` (complete), `virt-armv7` (serial REPL, disk, GIC,
ramfb + virtio input: the full desktop), `virt-aarch64` (never built).

## HAL contract

Every board HAL must implement these two headers exactly (plus `irq.h`
and `virtio_mmio.h` above):

### uart.h

```c
void uart_init(uint32_t baud);
void uart_putc(char c);
void uart_puts(const char* s);
char uart_getc(void);            /* blocking */
int  uart_getc_nonblock(char*);  /* returns 1 if char ready, 0 if not */
```

### timer.h

```c
uint64_t timer_read_us(void);    /* microseconds since boot (uses rdtime) */
void timer_arm_us(uint64_t us);  /* one-shot timer interrupt us from now */
void timer_disarm(void);         /* also what the timer's interrupt handler calls */
```

`kernel/reactor.c` arms the timer so that its idle `wfi` ends at the
scheduler's next timer. A board without a timer interrupt yet (virt-aarch64)
makes both no-ops and `cpu_wait` too: the idle wait then spins.

`timer_read_us` is used by `kernel/clock_shim.c` to implement `clock_gettime(CLOCK_MONOTONIC)`
for the beerlang scheduler's sleep/timer subsystem.

## Board candidates

| Board  | Chip                                 | Status   |
|--------|--------------------------------------|----------|
| mq-pro | Allwinner D1 (XuanTie C906, RV64GCV) | Sourcing |
| (TBD)  |                                      |          |
