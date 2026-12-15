/* Alles im SRAM. Kein Abschnitt liegt im Flash. */
MEMORY { RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 64K }
ENTRY(entry)
SECTIONS
{
    .image : {
        __image_start = .;
        KEEP(*(.vectors))
        *(.text*) *(.rodata*)
        . = ALIGN(4);
        __image_end = .;
    } > RAM
    .data : { *(.data*) } > RAM
    ASSERT(SIZEOF(.data) == 0, "keine vorbelegten Variablen: die Selbstpruefung braucht ein unveraendertes Abbild")
    .bss (NOLOAD) : { . = ALIGN(8); __bss_start = .; *(.bss*) *(COMMON) . = ALIGN(8); __bss_end = .; } > RAM
    __stack_top = ORIGIN(RAM) + LENGTH(RAM);
    /DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
