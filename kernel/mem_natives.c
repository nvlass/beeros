/* mem_natives.c — beer.mem namespace for beeros
 *
 * Provides raw MMIO read/write, memory fences, address-of (for DMA buffers),
 * and cooperative interrupt handling (the board's irq.h: PLIC, GIC, ...).
 *
 * Zero beerlang submodule changes. The 4-line reg() helper is replicated from
 * beerlang/src/runtime/core.c (it is static there, not exported).
 *
 * Interrupt model (cooperative):
 *   - the board's trap handler (e.g. virt-riscv hal/trap_handler.c) claims the IRQ and
 *     calls mem_irq_raise(), which sets its irq_pending flag
 *   - mem/irq-wait! parks the task on the IRQ (kernel/reactor.c) until the
 *     bit appears, then clears it and returns; the caller dispatches the
 *     stored handler
 *   - mem/irq-listen! (in lib/mem.beer) wraps irq-wait! + irq-handler + call
 *
 * DMA pattern:
 *   (def buf "...N bytes...") ; allocate a string as a byte buffer
 *   (mem/addr-of buf)         ; returns physical address of buf's char data[]
 *   (mem/write32! dma-addr-reg (mem/addr-of buf))
 */

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "docs.h"
#include "namespace.h"
#include "native.h"
#include "bstring.h"
#include "bytebuffer.h"
#include "symbol.h"
#include "memory.h"
#include "value.h"
#include "reader.h"
#include "compiler.h"
#include "task.h"
#include "function.h"
#include "vm.h"
#include "scheduler.h"
#include "vector.h"
#include "irq.h"
#include "mem_natives.h"
#include "virtio_mmio.h"
#include "uart.h"
#include "blob_loader.h"
#include "reactor_fds.h"

/* Generated at build time: xxd -i lib/mem.beer > kernel/mem_beer_blob.h */
#include "mem_beer_blob.h"

/* ── IRQ dispatch table ─────────────────────────────────────────────────── */
#ifndef IRQ_CONTROLLER
#define IRQ_CONTROLLER 1                 /* hal/irq.h: 0 if irq_enable is a stub */
#endif

#define MAX_IRQS MEM_MAX_IRQS            /* GIC: virtio-mmio SPIs reach ID 79 */
#define ALL_IRQS MEM_ALL_IRQS
static Value          irq_handlers[ALL_IRQS];
/* Set by the trap handler. A byte each, so clearing one is a plain store
 * that can't lose another IRQ's bit set in between. */
static volatile uint8_t irq_pending[ALL_IRQS];
/* Enabled through irq-enable!: masked when they fire, until irq-done! */
static uint8_t irq_oneshot[MAX_IRQS];
static uint8_t soft_used[MEM_SOFT_IRQS];

/* Called by the board's interrupt handler (interrupt context) */
void mem_irq_raise(uint32_t irq) {
    if (irq == 0 || irq >= MAX_IRQS) return;
    /* A level-triggered line stays raised until the driver's task has told
     * the device; held off until then, or it would fire again at once */
    if (irq_oneshot[irq]) irq_mask((int)irq);
    irq_pending[irq] = 1;
}

int mem_irq_is_pending(uint32_t irq) {
    return irq < ALL_IRQS && irq_pending[irq];
}

void mem_irq_set(uint32_t irq) {
    if (irq > 0 && irq < ALL_IRQS) irq_pending[irq] = 1;
}

/* ── reg() helper — replicated from core.c (static there) ──────────────── */
static void reg(Namespace* ns, const char* name, NativeFn fn) {
    Value f = native_function_new(-1, fn, name);
    namespace_define(ns, symbol_intern(name), f);
    object_release(f);
}

static void def_value(Namespace* ns, const char* name, Value v) {
    namespace_define(ns, symbol_intern(name), v);
    if (is_pointer(v)) object_release(v);
}

/* ── address extraction helper ──────────────────────────────────────────── */
static inline uintptr_t addr_arg(Value v) {
    return (uintptr_t)(uint64_t)untag_fixnum(v);
}

/* ── MMIO read natives ──────────────────────────────────────────────────── */

static Value native_mem_read8(VM* vm, int argc, Value* argv) {
    (void)vm;
    if (argc < 1) return VALUE_NIL;
    return make_fixnum((int64_t)(*(volatile uint8_t*)addr_arg(argv[0])));
}

static Value native_mem_read16(VM* vm, int argc, Value* argv) {
    (void)vm;
    if (argc < 1) return VALUE_NIL;
    return make_fixnum((int64_t)(*(volatile uint16_t*)addr_arg(argv[0])));
}

static Value native_mem_read32(VM* vm, int argc, Value* argv) {
    (void)vm;
    if (argc < 1) return VALUE_NIL;
    return make_fixnum((int64_t)(*(volatile uint32_t*)addr_arg(argv[0])));
}

static Value native_mem_read64(VM* vm, int argc, Value* argv) {
    (void)vm;
    if (argc < 1) return VALUE_NIL;
    return make_fixnum((int64_t)(*(volatile uint64_t*)addr_arg(argv[0])));
}

/* ── MMIO write natives ─────────────────────────────────────────────────── */

static Value native_mem_write8(VM* vm, int argc, Value* argv) {
    (void)vm;
    if (argc < 2) return VALUE_NIL;
    *(volatile uint8_t*)addr_arg(argv[0]) = (uint8_t)untag_fixnum(argv[1]);
    return VALUE_NIL;
}

static Value native_mem_write16(VM* vm, int argc, Value* argv) {
    (void)vm;
    if (argc < 2) return VALUE_NIL;
    *(volatile uint16_t*)addr_arg(argv[0]) = (uint16_t)untag_fixnum(argv[1]);
    return VALUE_NIL;
}

static Value native_mem_write32(VM* vm, int argc, Value* argv) {
    (void)vm;
    if (argc < 2) return VALUE_NIL;
    *(volatile uint32_t*)addr_arg(argv[0]) = (uint32_t)untag_fixnum(argv[1]);
    return VALUE_NIL;
}

static Value native_mem_write64(VM* vm, int argc, Value* argv) {
    (void)vm;
    if (argc < 2) return VALUE_NIL;
    *(volatile uint64_t*)addr_arg(argv[0]) = (uint64_t)untag_fixnum(argv[1]);
    return VALUE_NIL;
}

/* ── Memory fence natives ───────────────────────────────────────────────── */

static Value native_mem_fence(VM* vm, int argc, Value* argv) {
    (void)vm; (void)argc; (void)argv;
#ifdef __riscv
    __asm__ volatile("fence rw,rw" ::: "memory");
#elif defined(__aarch64__) || defined(__arm__)
    __asm__ volatile("dmb sy" ::: "memory");
#else
    __asm__ volatile("" ::: "memory");
#endif
    return VALUE_NIL;
}

static Value native_mem_fence_i(VM* vm, int argc, Value* argv) {
    (void)vm; (void)argc; (void)argv;
#ifdef __riscv
    __asm__ volatile("fence.i" ::: "memory");
#elif defined(__aarch64__) || defined(__arm__)
    __asm__ volatile("isb" ::: "memory");
#else
    __asm__ volatile("" ::: "memory");
#endif
    return VALUE_NIL;
}

/* ── DMA: addr-of ───────────────────────────────────────────────────────── */
/* Returns the physical address of a beerlang string's or bytebuffer's byte
 * region. Prefer a ByteBuffer for DMA buffers (mutable, not UTF-8-validated,
 * not NUL-padded): (def buf (beer.bytes/alloc n)). Strings still work for
 * existing call sites. The buffer is stable for its lifetime (refcounting
 * GC, no compaction).
 *
 * Uses string_cstr() / bytebuffer_data() rather than mirroring either
 * private struct — String's layout has a cached-hash field between
 * char_count and data[] that a hand mirror once missed (returned
 * data[] - 4). */

static Value native_mem_addr_of(VM* vm, int argc, Value* argv) {
    (void)vm;
    if (argc < 1 || !is_pointer(argv[0])) return make_fixnum(0);
    if (object_type(argv[0]) == TYPE_BYTEBUFFER) {
        return make_fixnum((int64_t)(uintptr_t)bytebuffer_data(argv[0]));
    }
    if (object_type(argv[0]) != TYPE_STRING) return make_fixnum(0);
    return make_fixnum((int64_t)(uintptr_t)string_cstr(argv[0]));
}

/* ── Interrupt natives ──────────────────────────────────────────────────── */

/* (mem/irq-register! n fn) — store fn as handler for IRQ n */
static Value native_mem_irq_register(VM* vm, int argc, Value* argv) {
    (void)vm;
    if (argc < 2 || !is_fixnum(argv[0])) return VALUE_NIL;
    int n = (int)untag_fixnum(argv[0]);
    if (n < 0 || n >= ALL_IRQS) return VALUE_NIL;
    if (is_pointer(irq_handlers[n])) object_release(irq_handlers[n]);
    irq_handlers[n] = argv[1];
    if (is_pointer(argv[1])) object_retain(argv[1]);
    return VALUE_NIL;
}

/* (mem/irq-handler n) — retrieve stored handler (nil if none) */
static Value native_mem_irq_handler(VM* vm, int argc, Value* argv) {
    (void)vm;
    if (argc < 1 || !is_fixnum(argv[0])) return VALUE_NIL;
    int n = (int)untag_fixnum(argv[0]);
    if (n < 0 || n >= ALL_IRQS) return VALUE_NIL;
    Value h = irq_handlers[n];
    if (is_pointer(h)) object_retain(h);
    return h;
}

/* (mem/irq-enable! n priority) — configure the interrupt controller for IRQ n */
static Value native_mem_irq_enable(VM* vm, int argc, Value* argv) {
    (void)vm;
    if (argc < 2 || !is_fixnum(argv[0]) || !is_fixnum(argv[1])) return VALUE_NIL;
    int n    = (int)untag_fixnum(argv[0]);
    int prio = (int)untag_fixnum(argv[1]);
    if (n <= 0 || n >= MAX_IRQS) return VALUE_NIL;
    irq_oneshot[n] = 1;
    irq_enable(n, prio);
    return VALUE_NIL;
}

/* (mem/irq-raise! n) — set IRQ n's pending bit from a task, as if it had
 * fired: wakes its irq-wait!er (a doorbell, e.g. for a second source of
 * input). The controller isn't touched. */
static Value native_mem_irq_raise(VM* vm, int argc, Value* argv) {
    (void)vm;
    if (argc < 1 || !is_fixnum(argv[0])) return VALUE_NIL;
    int n = (int)untag_fixnum(argv[0]);
    if (n <= 0 || n >= ALL_IRQS) return VALUE_NIL;
    irq_pending[n] = 1;
    return VALUE_NIL;
}

/* (mem/soft-irq) — a free software IRQ number (>= 128), or nil: a doorbell
 * for irq-raise! / irq-wait! between tasks. soft-irq-free! returns it. */
static Value native_mem_soft_irq(VM* vm, int argc, Value* argv) {
    (void)vm; (void)argc; (void)argv;
    for (int i = 0; i < MEM_SOFT_IRQS; i++) {
        if (!soft_used[i]) {
            soft_used[i] = 1;
            irq_pending[MAX_IRQS + i] = 0;
            return make_fixnum(MAX_IRQS + i);
        }
    }
    return VALUE_NIL;
}

static Value native_mem_soft_irq_free(VM* vm, int argc, Value* argv) {
    (void)vm;
    if (argc < 1 || !is_fixnum(argv[0])) return VALUE_NIL;
    int n = (int)untag_fixnum(argv[0]);
    if (n >= MAX_IRQS && n < ALL_IRQS) soft_used[n - MAX_IRQS] = 0;
    return VALUE_NIL;
}

/* (mem/irq-done! n) — let IRQ n through again after it fired. Call it once
 * the device has been told (its line dropped); still raised, it fires again
 * at once. */
static Value native_mem_irq_done(VM* vm, int argc, Value* argv) {
    (void)vm;
    if (argc < 1 || !is_fixnum(argv[0])) return VALUE_NIL;
    int n = (int)untag_fixnum(argv[0]);
    if (n <= 0 || n >= MAX_IRQS || !irq_oneshot[n]) return VALUE_NIL;
    irq_unmask(n);
    return VALUE_NIL;
}

/* (mem/irq-pending? n) — true if IRQ n has fired and not yet consumed */
static Value native_mem_irq_pending(VM* vm, int argc, Value* argv) {
    (void)vm;
    if (argc < 1 || !is_fixnum(argv[0])) return VALUE_FALSE;
    int n = (int)untag_fixnum(argv[0]);
    if (n < 0 || n >= ALL_IRQS) return VALUE_FALSE;
    return irq_pending[n] ? VALUE_TRUE : VALUE_FALSE;
}

/* (mem/irq-wait! n) — wait until IRQ n fires, then clear its pending bit.
 * In a task it parks on REACTOR_IRQ_FD(n) (kernel/reactor.c): the scheduler
 * runs other tasks, or wfi's, and retries this native once the bit is set.
 * Outside a task (C boot code) it waits in place. The interrupt source must
 * be enabled (mem/irq-enable!); the caller dispatches the handler
 * (mem/irq-listen! in lib/mem.beer). */
static Value native_mem_irq_wait(VM* vm, int argc, Value* argv) {
    if (argc < 1 || !is_fixnum(argv[0])) return VALUE_NIL;
    int n = (int)untag_fixnum(argv[0]);
    if (n <= 0 || n >= ALL_IRQS) return VALUE_NIL;
    if (!irq_pending[n] && scheduler_can_park(vm)) {
        scheduler_park_native(vm, REACTOR_IRQ_FD(n), false);
        return VALUE_NIL;
    }
    while (!irq_pending[n]) {
        unsigned long s = irq_save();
        if (!irq_pending[n]) cpu_wait();
        irq_restore(s);
    }
    irq_pending[n] = 0;
    return VALUE_NIL;
}

/* ── namespace registration ─────────────────────────────────────────────── */


/* Docs for (doc ...), meta and beer.help */
static const NativeDoc beer_mem_docs[] = {
    { "read8", "([addr])", "Volatile 8-bit read of MMIO/memory at addr." },
    { "read16", "([addr])", "Volatile 16-bit read at addr." },
    { "read32", "([addr])", "Volatile 32-bit read at addr." },
    { "read64", "([addr])", "Volatile 64-bit read at addr." },
    { "write8!", "([addr v])", "Volatile 8-bit write of v at addr." },
    { "write16!", "([addr v])", "Volatile 16-bit write of v at addr." },
    { "write32!", "([addr v])", "Volatile 32-bit write of v at addr." },
    { "write64!", "([addr v])", "Volatile 64-bit write of v at addr." },
    { "fence", "([])", "Memory barrier (RISC-V fence rw,rw, ARM dmb sy): order MMIO and DMA accesses." },
    { "fence-i", "([])", "Instruction-cache barrier (RISC-V fence.i, ARM isb), after writing code to memory." },
    { "addr-of", "([x])", "Physical address of a ByteBuffer's (or string's) data, for DMA; 0 for other values." },
    { "irq-register!", "([n f])", "Store fn f as the handler for interrupt n (called by irq-listen!)." },
    { "irq-handler", "([n])", "The handler stored for interrupt n, or nil." },
    { "irq-enable!", "([n prio])", "Enable interrupt n at priority prio in the board's interrupt controller. Each time it fires it is held off until (irq-done! n)." },
    { "irq-raise!", "([n])", "Set interrupt n's pending bit as if it had fired, waking its irq-wait!er; the interrupt controller isn't touched." },
    { "soft-irq", "([])", "A free software interrupt number (128 and up), or nil: raise it with irq-raise!, wait for it with irq-wait!. Return it with soft-irq-free!." },
    { "soft-irq-free!", "([n])", "Return software interrupt n (from soft-irq)." },
    { "irq-done!", "([n])", "Let interrupt n through again, once the device has been told (acknowledged); if it is still raised it fires again at once." },
    { "irq-pending?", "([n])", "Has interrupt n fired since it was last waited for? Never blocks." },
    { "irq-wait!", "([n])", "Wait until interrupt n fires (the task parks; others run, or the CPU idles), then clear it." },
};

void mem_register_natives(void) {
    docs_register("beer.mem", beer_mem_docs, sizeof beer_mem_docs / sizeof beer_mem_docs[0]);
    /* Initialise handler table to nil */
    for (int i = 0; i < ALL_IRQS; i++) irq_handlers[i] = VALUE_NIL;
    for (int i = 0; i < ALL_IRQS; i++) irq_pending[i] = 0;

    Namespace* ns = namespace_registry_get_or_create(
        global_namespace_registry, "beer.mem");

    reg(ns, "read8",          native_mem_read8);
    reg(ns, "read16",         native_mem_read16);
    reg(ns, "read32",         native_mem_read32);
    reg(ns, "read64",         native_mem_read64);
    reg(ns, "write8!",        native_mem_write8);
    reg(ns, "write16!",       native_mem_write16);
    reg(ns, "write32!",       native_mem_write32);
    reg(ns, "write64!",       native_mem_write64);
    reg(ns, "fence",          native_mem_fence);
    reg(ns, "fence-i",        native_mem_fence_i);
    reg(ns, "addr-of",        native_mem_addr_of);
    reg(ns, "irq-register!",  native_mem_irq_register);
    reg(ns, "irq-handler",    native_mem_irq_handler);
    reg(ns, "irq-enable!",    native_mem_irq_enable);
    reg(ns, "irq-pending?",   native_mem_irq_pending);
    reg(ns, "irq-wait!",      native_mem_irq_wait);
    reg(ns, "irq-done!",      native_mem_irq_done);
    reg(ns, "irq-raise!",     native_mem_irq_raise);
    reg(ns, "soft-irq",       native_mem_soft_irq);
    reg(ns, "soft-irq-free!", native_mem_soft_irq_free);

    /* The board, for the libraries' board-specific constants */
    def_value(ns, "board",              string_from_cstr(BEEROS_BOARD));
    def_value(ns, "virtio-mmio-base",   make_fixnum((int64_t)VIRTIO_MMIO_BASE));
    def_value(ns, "virtio-mmio-stride", make_fixnum((int64_t)VIRTIO_MMIO_STRIDE));
    def_value(ns, "virtio-mmio-slots",  make_fixnum(VIRTIO_MMIO_SLOTS));
    def_value(ns, "virtio-mmio-irq0",   make_fixnum(VIRTIO_MMIO_IRQ0));
    def_value(ns, "uart-irq",           make_fixnum(UART_IRQ));
    def_value(ns, "irqs?",              IRQ_CONTROLLER ? VALUE_TRUE : VALUE_FALSE);
}

/* ── load embedded lib/mem.beer ─────────────────────────────────────────── */

void mem_load_library(void) {
    beer_load_lib(lib_mem_beer, lib_mem_beer_len, "lib/mem.beer", "beer.mem");
}
