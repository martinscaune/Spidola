/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Memory layout of the STM32H743ZIT6 with 64 MB of SDRAM. */
ENTRY(Reset_Handler)

MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 2M
    DTCM (rw)   : ORIGIN = 0x20000000, LENGTH = 128K /* stack only: no wait states, and an overflow faults */
    RAM (rw)    : ORIGIN = 0x24000000, LENGTH = 512K /* AXI SRAM: variables, then the heap */
    DMA (rw)    : ORIGIN = 0x30000000, LENGTH = 32K  /* D2 SRAM1: buffers the DMA shares, not cached (memory.cpp) */
    SDRAM (rw)  : ORIGIN = 0xC0000000, LENGTH = 64M
}

_estack = ORIGIN(DTCM) + LENGTH(DTCM);

SECTIONS
{
    .isr_vector : { KEEP(*(.isr_vector)) } > FLASH
    .text :
    {
        *(.text .text.* .gnu.linkonce.t.*)
        KEEP(*(.init))
        KEEP(*(.fini))
        *(.rodata .rodata.* .gnu.linkonce.r.*)
        . = ALIGN(4);
    } > FLASH
    .ARM.extab : { *(.ARM.extab*) } > FLASH
    .ARM.exidx : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } > FLASH
    .init_array :
    {
        . = ALIGN(4);
        PROVIDE_HIDDEN(__preinit_array_start = .);
        KEEP(*(.preinit_array*))
        PROVIDE_HIDDEN(__preinit_array_end = .);
        PROVIDE_HIDDEN(__init_array_start = .);
        KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*) .init_array))
        PROVIDE_HIDDEN(__init_array_end = .);
        PROVIDE_HIDDEN(__fini_array_start = .);
        KEEP(*(.fini_array*))
        PROVIDE_HIDDEN(__fini_array_end = .);
    } > FLASH

    _sidata = LOADADDR(.data);
    .data : { . = ALIGN(4); _sdata = .; *(.data .data.*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH

    /* Not cleared at startup. Before .bss, whose pattern would match them too. */
    .dma (NOLOAD) : { *(.bss.dma) } > DMA
    .sdram (NOLOAD) : { *(.bss.sdram) } > SDRAM

    .bss (NOLOAD) : { . = ALIGN(4); _sbss = .; *(.bss .bss.* COMMON) . = ALIGN(4); _ebss = .; } > RAM
    _heap_start = ALIGN(8);
    _heap_end = ORIGIN(RAM) + LENGTH(RAM);
}
