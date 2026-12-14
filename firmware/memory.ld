ENTRY(Reset_Handler)
/* First 512 KiB of internal MRAM and SRAM, common to the candidate densities. */
MEMORY {
    MRAM (rx) : ORIGIN = 0x02000000, LENGTH = 512K
    SRAM (rwx) : ORIGIN = 0x22000000, LENGTH = 512K
}
SECTIONS {
    .vectors : { KEEP(*(.vectors)) } > MRAM
    .text : { *(.text*) *(.rodata*) *(.init) *(.fini) . = ALIGN(4); } > MRAM
    .ARM.extab : { *(.ARM.extab*) } > MRAM
    .ARM.exidx : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } > MRAM
    .data : ALIGN(8) { _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > SRAM AT> MRAM
    _sidata = LOADADDR(.data);
    .bss (NOLOAD) : ALIGN(8) { _sbss = .; *(.bss*) *(COMMON) . = ALIGN(8); _ebss = .; } > SRAM
    ASSERT(_sidata + SIZEOF(.data) <= 0x02040000, "CPU0 overlaps CPU1")
    .secondary 0x02040000 : { KEEP(*(.secondary)) } > MRAM
    _end = .; end = .;
    _stack_top = ORIGIN(SRAM) + LENGTH(SRAM);
    ASSERT(_ebss + 16K <= _stack_top, "SRAM overflow")
}
