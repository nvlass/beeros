/* start.S — ARMv7-A (Cortex-A7) bare-metal entry for qemu-system-arm -M virt
 *
 * QEMU loads the ELF at its link address (RAM at 0x40000000) and enters
 * _start in SVC mode, MMU and caches off. Secondary cores are parked.
 *
 * The MMU goes on early: with it off all data accesses are Strongly-ordered,
 * where unaligned loads/stores fault, and gcc emits them for ARMv7. One
 * level of 1 MiB sections maps the 4 GiB flat: RAM as Normal write-back
 * cacheable, everything else as Device, never executable.
 *
 * Not yet done for real hardware: D-cache invalidate by set/way before the
 * MMU goes on, ACTLR.SMP (QEMU models neither caches nor coherency).
 */

        .syntax  unified
        .arm

#define MODE_FIQ   0x11
#define MODE_IRQ   0x12
#define MODE_SVC   0x13
#define MODE_ABT   0x17
#define MODE_UND   0x1b
#define I_F        0xc0              /* IRQ and FIQ masked */

/* Short-descriptor section entries (B3.5.1): AP=0b11 (full access), domain 0 */
#define SECT_NORMAL 0x00011c0e       /* TEX=001 C=1 B=1: write-back, write-allocate; shareable */
#define SECT_DEVICE 0x00000c16       /* TEX=000 C=0 B=1: shareable device; XN */
#define RAM_MB_FIRST 0x400           /* 0x40000000 */
#define RAM_MB_END   0x800           /* to 0x80000000: any -m up to 1 GiB */

        .section .text.boot, "ax"
        .global  _start
_start:
        /* Park every core except core 0 (MPIDR.Aff0) */
        mrc     p15, 0, r0, c0, c0, 5
        ands    r0, r0, #0xff
        bne     .Lpark

        /* Each exception mode gets the small exception stack (the handlers
         * only report and halt); SVC gets the main stack */
        cpsid   if, #MODE_ABT
        ldr     sp, =_exc_stack_top
        cps     #MODE_UND
        ldr     sp, =_exc_stack_top
        cps     #MODE_IRQ
        ldr     sp, =_exc_stack_top
        cps     #MODE_FIQ
        ldr     sp, =_exc_stack_top
        cps     #MODE_SVC
        ldr     sp, =_stack_top

        /* Vectors: VBAR, with SCTLR.V cleared below (low vectors) */
        ldr     r0, =vectors
        mcr     p15, 0, r0, c12, c0, 0

        /* VFP/NEON: CPACR cp10/cp11 full access, then FPEXC.EN */
        mrc     p15, 0, r0, c1, c0, 2
        orr     r0, r0, #(0xf << 20)
        mcr     p15, 0, r0, c1, c0, 2
        isb
        mov     r0, #0x40000000
        vmsr    fpexc, r0

        /* Clear .tbss and .bss (word-aligned by the linker script) */
        mov     r2, #0
        ldr     r0, =__tbss_start
        ldr     r1, =__tbss_end
.Ltbss: cmp     r0, r1
        strlo   r2, [r0], #4
        blo     .Ltbss
        ldr     r0, =_bss_start
        ldr     r1, =_bss_end
.Lbss:  cmp     r0, r1
        strlo   r2, [r0], #4
        blo     .Lbss

        /* Translation table: 4096 section entries */
        ldr     r0, =_pgtable
        mov     r1, #0                      /* MiB index */
        ldr     r3, =SECT_DEVICE
        ldr     r4, =SECT_NORMAL
.Lpt:   cmp     r1, #RAM_MB_FIRST
        movlo   r2, r3
        blo     .Lpt_set
        cmp     r1, #RAM_MB_END
        movlo   r2, r4
        movhs   r2, r3
.Lpt_set:
        orr     r2, r2, r1, lsl #20
        str     r2, [r0, r1, lsl #2]
        add     r1, r1, #1
        cmp     r1, #4096
        blo     .Lpt

        /* MMU on: TTBCR=0 (TTBR0 only), TTBR0, domain 0 client */
        mov     r1, #0
        mcr     p15, 0, r1, c2, c0, 2       /* TTBCR */
        mcr     p15, 0, r0, c2, c0, 0       /* TTBR0 */
        mov     r1, #1
        mcr     p15, 0, r1, c3, c0, 0       /* DACR */
        mov     r1, #0
        mcr     p15, 0, r1, c8, c7, 0       /* TLBIALL */
        mcr     p15, 0, r1, c7, c5, 0       /* ICIALLU */
        mcr     p15, 0, r1, c7, c5, 6       /* BPIALL */
        dsb
        isb
        mrc     p15, 0, r1, c1, c0, 0       /* SCTLR */
        ldr     r2, =(1 << 0) | (1 << 2) | (1 << 11) | (1 << 12)   /* M C Z I */
        orr     r1, r1, r2
        ldr     r2, =(1 << 1) | (1 << 13) | (1 << 28) | (1 << 29)  /* A V TRE AFE */
        bic     r1, r1, r2
        mcr     p15, 0, r1, c1, c0, 0
        isb

        /* Thread pointer for picolibc's TLS (errno): TPIDRURO = TLS block
         * minus the TCB, as _set_tls computes it. .tdata is used in place. */
        ldr     r0, =__tls_base
        bl      _set_tls

        /* Interrupts: the GIC on, then IRQs unmasked (sources stay disabled
         * until irq_enable) */
        bl      gic_init
        cpsie   i

        bl      beeros_main

        /* beeros_main should never return; halt if it does */
.Lhalt: wfi
        b       .Lhalt

.Lpark: wfe
        b       .Lpark

/* ── exception vectors: IRQs go to the GIC, the rest report and halt ───── */

        .align  5
vectors:
        b       _start
        b       .Lundef
        b       .Lsvc
        b       .Lpabt
        b       .Ldabt
        b       .Lhalt
        b       irq_entry
        b       .Lfiq

.Lundef: mov    r0, #1
        b       .Lfatal
.Lsvc:  mov     r0, #2
        b       .Lfatal
.Lpabt: mov     r0, #3
        b       .Lfatal
.Ldabt: mov     r0, #4
        b       .Lfatal
.Lfiq:  mov     r0, #7
.Lfatal:
        mov     r1, lr
        mrs     r2, spsr
        bl      exception_fatal
        b       .Lhalt

/* IRQ: taken from SVC (the kernel) with IRQs masked, so never nested.
 * Saves the return state and the AAPCS caller-saved registers, integer and
 * VFP (gcc uses d registers for copies), on the SVC stack, which it aligns
 * to 8 for the C call; gic_irq_dispatch() runs with IRQs still masked. */
irq_entry:
        sub     lr, lr, #4
        srsdb   sp!, #MODE_SVC              /* lr_irq, spsr_irq */
        cps     #MODE_SVC
        push    {r0-r3, r12, lr}
        vmrs    r0, fpscr
        vpush   {d0-d7}
        vpush   {d16-d31}
        and     r1, sp, #4
        sub     sp, sp, r1
        push    {r0, r1}                    /* fpscr, alignment pad */
        bl      gic_irq_dispatch
        pop     {r0, r1}
        add     sp, sp, r1
        vpop    {d16-d31}
        vpop    {d0-d7}
        vmsr    fpscr, r0
        pop     {r0-r3, r12, lr}
        rfeia   sp!
