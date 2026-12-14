ENTRY(secondary)
MEMORY {
    CODE (rx) : ORIGIN = 0x02040000, LENGTH = 256K
}
SECTIONS {
    .vectors : { KEEP(*(.vectors)) } > CODE
    .text : { *(.text*) *(.rodata*) . = ALIGN(4); } > CODE
}
