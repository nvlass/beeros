/* start.S — RISC-V bare-metal entry for qemu-system-riscv64 -M virt
 *
 * Reset vector: 0x80000000 (DRAM base on the virt machine).
 * Secondary harts are parked here; only hart 0 initialises the system.
 */

        .section .text.boot, "ax"
        .global  _start
_start:
        /* Park every hart except hart 0 */
        csrr    t0, mhartid
        bnez    t0, .Lpark

        /* Stack */
        la      sp, _stack_top

        /* Enable FPU: mstatus.FS = 01 (Initial) — gcc uses fld/fsd to copy structs */
        li      t0, 0x2000
        csrs    mstatus, t0

        /* Thread pointer — required for picolibc TLS (errno, etc.) */
        la      tp, __tls_base

        /* Clear .tbss (TLS zero-initialized data) */
        la      t0, __tbss_start
        la      t1, __tbss_end
.Ltbss: bgeu    t0, t1, .Lbss_init
        sd      zero, 0(t0)
        addi    t0, t0, 8
        j       .Ltbss

        /* Clear .bss */
.Lbss_init:
        la      t0, _bss_start
        la      t1, _bss_end
.Lbss:  bgeu    t0, t1, .Ltrap
        sd      zero, 0(t0)
        addi    t0, t0, 8
        j       .Lbss

        /* Wire M-mode trap vector (direct mode: all traps → trap_vector) */
.Ltrap: la      t0, trap_vector
        csrw    mtvec, t0

        /* Enable M-mode external interrupts (PLIC) in mie. Not the timer:
         * mtimecmp's reset value 0 keeps MTIP set; timer_arm_us (hal/timer.c)
         * sets MTIE once it has programmed mtimecmp. mstatus.MIE is set last so interrupts only fire after mtvec
         * is ready */
        li      t0, (1 << 11)              /* MEIE */
        csrs    mie, t0
        li      t0, (1 << 3)               /* mstatus.MIE */
        csrs    mstatus, t0

.Lcall: call    beeros_main

        /* beeros_main should never return; halt if it does */
.Lhalt: wfi
        j       .Lhalt

.Lpark: wfi
        j       .Lpark
