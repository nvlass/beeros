/* console.c — serial console input: receive ring, interrupt keys
 *
 * With receive interrupts on, the trap handler drains the UART into a
 * ring, so the interrupt keys are seen even while a form hogs the CPU or
 * never reads input:
 *   Ctrl-\ or a serial BREAK   always: vm_request_interrupt()
 *   Ctrl-C                     while a form runs and ctrl-c-interrupts is on
 * Either one also drops the bytes typed ahead. beerlang delivers the
 * interrupt to the foreground task (the REPL's form) between quanta.
 */

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "docs.h"
#include "console.h"
#include "bstring.h"
#include "stream.h"
#include "vector.h"
#include "uart.h"
#include "namespace.h"
#include "native.h"
#include "value.h"
#include "symbol.h"
#include "function.h"
#include "memory.h"
#include "vm.h"
#include "mem_natives.h"

#define RING_SIZE 256           /* power of two */

static volatile uint8_t  ring[RING_SIZE];
static volatile uint32_t ring_head;    /* written by the trap handler */
static volatile uint32_t ring_tail;    /* written by the reader */
static volatile uint32_t drop_before;  /* typed-ahead bytes before this go */
static volatile bool     drop;
static bool irq_mode;

static volatile bool reading;
static volatile bool ctrl_c_interrupts = true;

#define CTRL_C          0x03
#define CTRL_BACKSLASH  0x1C

void console_rx(uint8_t b, bool is_break) {
    if (is_break || b == CTRL_BACKSLASH || (b == CTRL_C && ctrl_c_interrupts && !reading)) {
        drop_before = ring_head;           /* the reader drops them: it owns ring_tail */
        drop = true;
        vm_request_interrupt();
        return;
    }
    uint32_t h = ring_head;
    if (h - ring_tail >= RING_SIZE) return;   /* full: drop */
    ring[h & (RING_SIZE - 1)] = b;
    __asm__ volatile("" ::: "memory");
    ring_head = h + 1;
}

int console_getc_nonblock(char* c) {
    if (!irq_mode) return uart_getc_nonblock(c);
    uint32_t t = ring_tail;
    if (drop) {
        drop = false;
        uint32_t d = drop_before;
        if ((int32_t)(d - t) > 0) t = d;   /* never back over bytes already read */
    }
    if (t == ring_head) { ring_tail = t; return 0; }
    *c = (char)ring[t & (RING_SIZE - 1)];
    __asm__ volatile("" ::: "memory");
    ring_tail = t + 1;
    return 1;
}

int console_rx_ready(void) {
    return !irq_mode || ring_head != ring_tail;
}

void console_set_reading(bool r) { reading = r; }

void console_init(void) {
    irq_mode = uart_rx_irq_enable() != 0;
}

/* ── beer.tty natives ───────────────────────────────────────────────────── */

/* (beer.tty/uart-byte) => next received byte, or nil */
static Value native_uart_byte(VM* vm, int argc, Value* argv) {
    (void)vm; (void)argc; (void)argv;
    char c;
    return console_getc_nonblock(&c) ? make_fixnum((uint8_t)c) : VALUE_NIL;
}

/* (beer.tty/ctrl-c-interrupts! on?) — off for programs that want Ctrl-C as a key */
static Value native_ctrl_c_set(VM* vm, int argc, Value* argv) {
    if (argc != 1) { vm_error(vm, "ctrl-c-interrupts!: takes one argument"); return VALUE_NIL; }
    ctrl_c_interrupts = !is_nil(argv[0]) && !is_false(argv[0]);
    return VALUE_NIL;
}

/* (beer.tty/ctrl-c-interrupts?) => does Ctrl-C interrupt right now */
static Value native_ctrl_c_get(VM* vm, int argc, Value* argv) {
    (void)vm; (void)argc; (void)argv;
    return (ctrl_c_interrupts && !reading) ? VALUE_TRUE : VALUE_FALSE;
}

/* ── capture streams ───────────────────────────────────────────────────── */

/* (capture-stream) is an output stream whose bytes are kept in a buffer
 * instead of going anywhere; another task drains it with take-output. A
 * REPL binds *out* to one and its terminal draws what arrives. The streams
 * use fds CAPTURE_FD0.. that only beeros's write() knows. LF becomes
 * CR LF, as on the UART. */

#define CAPTURES    32
#define CAPTURE_FD0 3
#define CAPTURE_MAX (64 * 1024)  /* beyond this, output is dropped */

typedef struct {
    bool   used;
    char*  buf;
    size_t len, cap;
    int    notify;            /* software IRQ raised on every write, or 0 */
} Capture;

static Capture captures[CAPTURES];

static void capture_put(Capture* c, char ch) {
    if (c->len >= c->cap) {
        if (c->cap >= CAPTURE_MAX) return;
        size_t cap = c->cap ? c->cap * 2 : 256;
        char* b = realloc(c->buf, cap);
        if (!b) return;
        c->buf = b; c->cap = cap;
    }
    c->buf[c->len++] = ch;
}

void console_write(const char* s, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '\n') uart_putc('\r');
        uart_putc(s[i]);
    }
}

int console_capture_write(int fd, const char* s, size_t n) {
    int i = fd - CAPTURE_FD0;
    if (i < 0 || i >= CAPTURES || !captures[i].used) return -1;
    for (size_t k = 0; k < n; k++) {
        if (s[k] == '\n') capture_put(&captures[i], '\r');
        capture_put(&captures[i], s[k]);
    }
    if (captures[i].notify) mem_irq_set((uint32_t)captures[i].notify);
    return (int)n;
}

/* (beer.tty/capture-stream) => [stream slot] */
static Value native_capture_stream(VM* vm, int argc, Value* argv) {
    (void)argc; (void)argv;
    for (int i = 0; i < CAPTURES; i++) {
        if (!captures[i].used) {
            captures[i].used = true;
            captures[i].len = 0;
            captures[i].notify = 0;
            Value st = stream_from_fd(CAPTURE_FD0 + i, false, true, false, STREAM_STDOUT);
            Value items[2] = { st, make_fixnum(i) };
            Value v = vector_from_array(items, 2);
            object_release(st);
            return v;
        }
    }
    vm_error(vm, "capture-stream: no free slot");
    return VALUE_NIL;
}

static Capture* slot_arg(VM* vm, const char* who, int argc, Value* argv) {
    if (argc != 1 || !is_fixnum(argv[0]) || untag_fixnum(argv[0]) < 0 ||
        untag_fixnum(argv[0]) >= CAPTURES) {
        char msg[80];
        snprintf(msg, sizeof msg, "%s: takes a slot from capture-stream", who);
        vm_error(vm, msg);
        return NULL;
    }
    return &captures[untag_fixnum(argv[0])];
}

/* Bytes of an incomplete UTF-8 sequence at the end of b[0..n) */
static size_t utf8_tail(const char* b, size_t n) {
    for (size_t k = 1; k <= 3 && k <= n; k++) {
        uint8_t c = (uint8_t)b[n - k];
        if ((c & 0xC0) == 0x80) continue;          /* continuation byte */
        size_t need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
        return need > k ? k : 0;
    }
    return 0;
}

/* (beer.tty/take-output slot) => what the task wrote since, or nil */
static Value native_take_output(VM* vm, int argc, Value* argv) {
    Capture* c = slot_arg(vm, "take-output", argc, argv);
    if (!c || c->len == 0) return VALUE_NIL;
    size_t keep = utf8_tail(c->buf, c->len);
    size_t n = c->len - keep;
    if (n == 0) return VALUE_NIL;
    Value s = string_from_buffer(c->buf, n);
    memmove(c->buf, c->buf + n, keep);
    c->len = keep;
    return s;
}

/* (beer.tty/release-output! slot) — free the slot; its stream then fails */
static Value native_release_output(VM* vm, int argc, Value* argv) {
    Capture* c = slot_arg(vm, "release-output!", argc, argv);
    if (!c) return VALUE_NIL;
    c->used = false;
    c->len = 0;
    c->notify = 0;
    return VALUE_NIL;
}

/* (beer.tty/capture-notify! slot n) — raise software IRQ n (beer.mem/
 * soft-irq) whenever the slot's stream is written; nil stops it */
static Value native_capture_notify(VM* vm, int argc, Value* argv) {
    Capture* c = slot_arg(vm, "capture-notify!", argc > 0 ? 1 : 0, argv);
    if (!c) return VALUE_NIL;
    c->notify = (argc > 1 && is_fixnum(argv[1])) ? (int)untag_fixnum(argv[1]) : 0;
    return VALUE_NIL;
}

static void reg(Namespace* ns, const char* name, NativeFn fn) {
    Value f = native_function_new(-1, fn, name);
    namespace_define(ns, symbol_intern(name), f);
    object_release(f);
}


/* Docs for (doc ...), meta and beer.help */
static const NativeDoc beer_tty_docs[] = {
    { "uart-byte", "([])", "The next byte received on the serial port, or nil (interrupt-driven ring)." },
    { "ctrl-c-interrupts!", "([on?])", "Whether Ctrl-C on the serial port interrupts the running form (off: it is a key)." },
    { "ctrl-c-interrupts?", "([])", "Does Ctrl-C interrupt right now?" },
    { "capture-stream", "([])", "[stream slot]: an output stream whose bytes are kept for take-output (bind *out* to it)." },
    { "take-output", "([slot])", "What was written to the capture stream since last time, or nil." },
    { "release-output!", "([slot])", "Free a capture slot." },
    { "capture-notify!", "([slot n])", "Raise software interrupt n (beer.mem/soft-irq) whenever the slot's stream is written, so a reader can irq-wait! for output; n nil stops it." },
};

void console_register_natives(void) {
    docs_register("beer.tty", beer_tty_docs, sizeof beer_tty_docs / sizeof beer_tty_docs[0]);
    Namespace* ns = namespace_registry_get_or_create(global_namespace_registry, "beer.tty");
    reg(ns, "uart-byte",          native_uart_byte);
    reg(ns, "ctrl-c-interrupts!", native_ctrl_c_set);
    reg(ns, "ctrl-c-interrupts?", native_ctrl_c_get);
    reg(ns, "capture-stream",     native_capture_stream);
    reg(ns, "take-output",        native_take_output);
    reg(ns, "release-output!",    native_release_output);
    reg(ns, "capture-notify!",    native_capture_notify);
}
