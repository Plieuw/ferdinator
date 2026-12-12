/* QEMU mps2-an386 (Cortex-M4F): 4 MB code SRAM at 0, 4 MB data SRAM at 0x20000000 */
MEMORY
{
    CODE (rx)  : ORIGIN = 0x00000000, LENGTH = 4M
    RAM  (rwx) : ORIGIN = 0x20000000, LENGTH = 4M
}
ENTRY(Reset_Handler)
SECTIONS
{
    .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) *(.fastrun*)
              . = ALIGN(4); KEEP(*(.init)) KEEP(*(.fini))
              __preinit_array_start = .; KEEP(*(.preinit_array)) __preinit_array_end = .;
              __init_array_start = .; KEEP(*(SORT(.init_array.*))) KEEP(*(.init_array)) __init_array_end = .;
              __fini_array_start = .; KEEP(*(.fini_array)) __fini_array_end = .; } > CODE
    .ARM.exidx : { *(.ARM.exidx*) } > CODE
    .data : { *(.data*) } > RAM
    .bss (NOLOAD) : { __bss_start__ = .; *(.bss*) *(COMMON) . = ALIGN(8); __bss_end__ = .; } > RAM
    end = .; _end = .; __end__ = .;
    __StackTop = ORIGIN(RAM) + LENGTH(RAM);
    __stack = __StackTop;
}
