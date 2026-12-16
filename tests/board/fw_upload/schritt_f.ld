/* Schritt F: wie Schritt E, dazu der Datensatz mit den Zugangsdaten in den letzten 2 KB (getrennt geladen). Kein Abschnitt im Flash. */
MEMORY {
    RAM  (rwx) : ORIGIN = 0x20000000, LENGTH = 40K
    BLOB (r)   : ORIGIN = 0x2000A000, LENGTH = 212K
    NVRAM (r)  : ORIGIN = 0x2003F000, LENGTH = 2K
    CONFIG (r) : ORIGIN = 0x2003F800, LENGTH = 2K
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
    __nvram = ORIGIN(NVRAM);
    ASSERT(ORIGIN(BLOB) + LENGTH(BLOB) <= __nvram, "Firmware und NVRAM ueberschneiden sich")
    __config = ORIGIN(CONFIG);
    ASSERT(ORIGIN(NVRAM) + LENGTH(NVRAM) <= __config, "NVRAM und Konfiguration ueberschneiden sich")
    ASSERT(ORIGIN(CONFIG) + LENGTH(CONFIG) == 0x20040000, "RAM-Ende des STM32F412 falsch")
    /DISCARD/ : { *(.ARM.*) *(.comment) *(.note*) }
}
