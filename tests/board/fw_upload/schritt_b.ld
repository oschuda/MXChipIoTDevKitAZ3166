/* Schritt B: Programm in den ersten 40 KB, dahinter die Chip-Firmware (getrennt geladen). Kein Abschnitt im Flash. */
MEMORY {
    RAM  (rwx) : ORIGIN = 0x20000000, LENGTH = 40K
    BLOB (r)   : ORIGIN = 0x2000A000, LENGTH = 216K
}
ENTRY(entry)
__blob_size = 213732;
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
    __blob = ORIGIN(BLOB);
    ASSERT(__stack_top - __bss_end >= 8K, "weniger als 8 KB Stack")
    ASSERT(__stack_top <= __blob, "Stack und Chip-Firmware ueberschneiden sich")
    ASSERT(__blob + __blob_size <= ORIGIN(BLOB) + LENGTH(BLOB), "Chip-Firmware passt nicht ins RAM")
    ASSERT(ORIGIN(BLOB) + LENGTH(BLOB) == 0x20040000, "RAM-Ende des STM32F412 falsch")
    /DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
