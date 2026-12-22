/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* Felucca memory map.
 * Code + constants execute in place from XIP (validated body at 0x02001000; stub at 0x02000120).
 * 0x01C00000..0x01C07F00 holds .ram_text (code that must run while the flash
 * is busy: the flash driver), .c1_text (the second core's waiting loop, fm1_cpu1.h, and the hot audio functions
 * named there: RAM code never occupies the flash cache both cores share) and, after them, .lowram
 * (sloop-lab: the reverb lines, the second core's stacks and the render split's scratch; before this patch that
 * SRAM sat unused: Felucca kept 0x01C06000..0x01C08000 for RAM-run debug, which SLOOP has no build for). crt0.S
 * writes the SPL's state at 0x01C07F20: the region stops at 0x01C07F00. main.c proves and zeroes .lowram at boot.
 * RAM  : .data/.bss; boundary with POOL sized for 10,000 RAM events
 * POOL : big zero-initialised buffers (FX lines, canvases), section .pool
 * STACKS with 256-byte guard bands; NOINIT survives resets and UBOOT entry.
 * 0x01C7C000..0x01C7C01F is reserved for the independent stub mailbox.
 * 0x01C7FD50.. is reserved: boot_info, boot-state mailbox, vector table. */
MEMORY
{
    XIP    (rx)  : ORIGIN = 0x02001000, LENGTH = 0xBB000
    RAMTEXT (rwx): ORIGIN = 0x01C00000, LENGTH = 0x7F00
    RAM    (rwx) : ORIGIN = 0x01C08000, LENGTH = 0x10300   /* 6 Dec 2026: 4,864 B moved to POOL for the 42-row scope canvas */
    POOL   (rw)  : ORIGIN = 0x01C18300, LENGTH = 0x5BD00
    NOINIT (rw)  : ORIGIN = 0x01C7C020, LENGTH = 0x3D30
}
SECTIONS
{
    _ram_capacity = LENGTH(RAM);
    _pool_capacity = LENGTH(POOL);
    .ram_text : AT(_etext) { _rt_start = .; KEEP(*(.ram_text*)) . = ALIGN(4); } > RAMTEXT
    _rt_load = LOADADDR(.ram_text);
    /* Before .text so the named hot functions land here, not in flash; load addresses keep the flash order. */
    .c1_text : AT(_etext + SIZEOF(.ram_text)) { _c1_start = .; KEEP(*(.c1_text*)) *(.text.lal_drive_run) *(.text.mini_master_process) *(.text.dd_run_held) *(.text.mix_part_legacy) *(.text.fx_buses) *(.text.fx_reverb) *(.text.fx_chorus) *(.text.env_coef) *(.text.mini_scope_silence) *(.text.fx_begin_rev) *(.text.trk_note_on_ready) *(.text.mono_play) *(.text.voice_oldest_of) *(.text.brk_level) *(.text.voice_start_admitted) *(.text.additive_note_on) *(.text.voice_shared_fits) *(.text.voice_shared_used) *(.text.voice_shared_active) *(.text.voice_steal_find_for) *(.text.voice_steal_retire) *(.text.analog_voice_refresh)
        /* Keep both ADPCM readers out of the shared flash cache during pitched kit playback. */
        *(.text.brk_stream) *(.text.brk_overlap)
        . = ALIGN(4); . = MAX(., _c1_start + 16000); /* keeps RAMTEXT/lowram where hot_layout.ld was tuned (drum AHR removal shrank it) */ _c1_end = .; } > RAMTEXT
    _c1_load = LOADADDR(.c1_text);
    .text : { KEEP(*(.text.crt0))
INCLUDE firmware/hot_layout.ld
        *(.text*) *(.rodata*) . = ALIGN(4); } > XIP
    /* Foreground master paint must not shift hot code or constants as it changes. */
    .master_ui : { KEEP(*(.master_ui*)) . = ALIGN(4); _etext = .; } > XIP
    _master_ui_load = LOADADDR(.master_ui);
    _rt_end = _c1_end;                  /* the guard's RAM code window covers both (fm1_cpu1.h) */
    /* the SRAM left below the RAM region: section(".lowram") buffers and the second core's stacks (fm1_cpu1.S
     * .bss.c1stack), outside the guard's RAM code window; zeroed at boot as .pool is (main.c lowram_test) */
    .lowram (NOLOAD) : { . = ALIGN(8); _lr_start = .; *(.lowram*) . = ALIGN(4); _lr_end = .; } > RAMTEXT
    /* The second core's stacks (fm1_cpu1.S) sit at the top of the NOINIT region, which nothing else used: that
     * leaves the SRAM below the RAM region to hot code and tables. Before .bss so it does not claim them; the
     * retained data keeps its addresses. The core marks its stack at each start (fm1_cpu1.h). */
    .c1stack 0x01C7FD50 - 0x1100 (NOLOAD) : { _c1stack_start = .; *(.bss.c1stack) }
    /* section(".hipool"): the 3.9 KiB left under those stacks, zeroed at boot as .pool is (main.c). */
    .hipool 0x01C7FD50 - 0x1100 - 0xF38 (NOLOAD) : { _hp_start = .; *(.hipool*) . = ALIGN(4); _hp_end = .; }
    ASSERT(_hp_end <= _c1stack_start, ".hipool reaches the second core's stacks")
    .data : AT(_etext + SIZEOF(.ram_text) + SIZEOF(.c1_text)) { . = ALIGN(4); _data_start = .; *(.data*) *(.sdata*) . = ALIGN(4); _data_end = .; } > RAM
    _data_load = LOADADDR(.data);
    .bss (NOLOAD) : { _bss_start = .; *(.bss*) *(.sbss*) *(COMMON) . = ALIGN(4); _bss_end = .; } > RAM
    .pool (NOLOAD) : { _pool_start = .; *(.pool*) . = ALIGN(4); _pool_end = .; } > POOL
    .noinit (NOLOAD) : { *(.noinit*) } > NOINIT
    /* Disposable worker checkpoint follows retained settings/scope at their existing addresses. */
    .recovery (NOLOAD) : { . = ALIGN(4); _recovery_start = .; *(.recovery*) _recovery_end = .; } > NOINIT
    ASSERT(_recovery_end <= _hp_start, "retained data reaches .hipool")
    /* Disposable role FX follows existing retained data/checkpoints without moving them. */
    _guard0 = 0x01C74000; _ustack_lo = 0x01C74100; _ustack_top = 0x01C7A000;
    _guard1 = 0x01C7A000; _sstack_lo = 0x01C7A100; _sstack_top = 0x01C7C000;
    ASSERT(ORIGIN(POOL) + LENGTH(POOL) <= _guard0, "the pool reaches the main stack's guard band")
    ASSERT(_ustack_lo - _guard0 == 0x100 && _sstack_lo - _guard1 == 0x100, "a stack's guard band is not 256 B")
    ASSERT(_ustack_top - _ustack_lo == 24320 && _ustack_top <= _guard1, "core 0's main stack is not 24320 B")
    ASSERT(_sstack_top - _sstack_lo == 7936, "the interrupts' stack moved")
    /DISCARD/ : { *(.comment) *(.note*) }
}
