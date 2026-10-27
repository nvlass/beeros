OUTPUT_ARCH(arm)
ENTRY(_start)

MEMORY {
    RAM (rwx) : ORIGIN = 0x40000000, LENGTH = 256M
}

SECTIONS {
    . = 0x40000000;

    .text : {
        *(.text.boot)
        *(.text*)
    } > RAM

    .rodata : ALIGN(4) {
        *(.rodata*)
    } > RAM

    /* Unwind tables: unused (no C++ exceptions), but libgcc refers to them */
    .ARM.exidx : ALIGN(4) {
        __exidx_start = .;
        *(.ARM.exidx*)
        __exidx_end = .;
    } > RAM

    .data : ALIGN(4) {
        *(.data*)
    } > RAM

    /* TLS initialized data (picolibc uses thread_local errno etc.) */
    .tdata : ALIGN(8) {
        __tdata_start = .;
        *(.tdata .tdata.*)
        . = ALIGN(8);
        __tdata_end = .;
    } > RAM

    /* TLS zero-initialized data — cleared by start.S alongside .bss */
    .tbss (NOLOAD) : ALIGN(8) {
        __tbss_start = .;
        *(.tbss .tbss.*)
        *(TCOMMON)
        . = ALIGN(8);
        __tbss_end = .;
    } > RAM

    /* The TLS block starts at .tdata; tp sits one TCB (8 bytes, or the TLS
     * alignment if larger) below it (ARM EABI variant 1, picolibc _set_tls) */
    __tls_base = __tdata_start;
    __arm32_tls_tcb_offset = MAX(8, MAX(ALIGNOF(.tdata), ALIGNOF(.tbss)));

    /* Reserve the one .tbss copy, which is NOBITS (see virt-riscv.ld) */
    .tbss_space (NOLOAD) : {
        . = . + SIZEOF(.tbss);
    } > RAM

    .bss : ALIGN(8) {
        _bss_start = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _bss_end = .;
    } > RAM

    /* 16 KiB translation table (16 KiB aligned) and the exception stack:
     * filled by start.S, not cleared */
    .pgtable (NOLOAD) : ALIGN(16384) {
        _pgtable = .;
        . = . + 16384;
        . = . + 4096;
        _exc_stack_top = .;
    } > RAM

    . = ALIGN(16);
    _end        = .;
    __heap_start = .;

    /* From the top of RAM: 256 KiB stack, then 4 MiB for a framebuffer;
     * the heap fills the gap below them */
    _stack_top  = ORIGIN(RAM) + LENGTH(RAM);
    __fb_start  = _stack_top - 0x40000 - 0x400000;
    __heap_end  = __fb_start;
}
