/* Linker script for Breeze OS compatible programs: load at 32 MiB. */
ENTRY(_start)

SECTIONS
{
    . = 0x02000000;
    .text : { *(.text*) }
    . = ALIGN(16);
    .rodata : { *(.rodata*) }
    . = ALIGN(16);
    .data : { *(.data*) }
    . = ALIGN(16);
    .bss : { *(.bss*) *(COMMON) }
}
