/*
 * Linker-Skript für STM32F412RG auf dem MXChip AZ3166 (Phase 1, AP 2).
 *
 * Speicher laut Referenz-Linker (REF-012): Flash 1 MB ab 0x08000000, SRAM 128 KB ab 0x20000000.
 * Die Adresse ist aus dem Linker des Referenzcodes belegt, aber nicht auf dem Board verifiziert.
 */

ENTRY(Reset_Handler)

/* Mindestreserve für den Stack (Richtwert, [PLAUSIBEL]) */
_stack_reserve = 8K;

/*
 * RAM-Länge: 128 KB ab 0x20000000. Das ist der Bereich, den der Referenz-Linker (eclipse-threadx/iot-devkit,
 * MXChip_AZ3166.ld, REF-012) nutzt. Der STM32F412 hat laut Herstellerangabe 256 KB SRAM, der Zusatzbereich
 * ist nicht belegt. Eine Erweiterung auf 256 KB erst nach Prüfung im Referenzhandbuch RM0402 [UNBEKANNT].
 *
 * Flash-Ursprung 0x08000000 entspricht dem Referenz-Linker (1024 KB). Ein Bootloader-Versatz wird dort nicht
 * verwendet. Ob das MXChip-System einen Bootloader mitbringt, ist nicht geprüft (siehe docs/phase1-grundgeruest.md).
 */
MEMORY
{
    FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 1024K
    RAM   (xrw) : ORIGIN = 0x20000000, LENGTH = 128K
}

SECTIONS
{
    .isr_vector :
    {
        . = ALIGN(4);
        KEEP(*(.isr_vector))
        . = ALIGN(4);
    } > FLASH

    .text :
    {
        . = ALIGN(4);
        *(.text)
        *(.text*)
        *(.glue_7)
        *(.glue_7t)
        *(.eh_frame)
        KEEP(*(.init))
        KEEP(*(.fini))
        . = ALIGN(4);
    } > FLASH

    .rodata :
    {
        . = ALIGN(4);
        *(.rodata)
        *(.rodata*)
        . = ALIGN(4);
    } > FLASH

    .ARM.extab (READONLY) :
    {
        *(.ARM.extab* .gnu.linkonce.armextab.*)
    } > FLASH

    .ARM (READONLY) :
    {
        __exidx_start = .;
        *(.ARM.exidx*)
        __exidx_end = .;
    } > FLASH

    .preinit_array (READONLY) :
    {
        PROVIDE_HIDDEN(__preinit_array_start = .);
        KEEP(*(.preinit_array*))
        PROVIDE_HIDDEN(__preinit_array_end = .);
    } > FLASH

    .init_array (READONLY) :
    {
        PROVIDE_HIDDEN(__init_array_start = .);
        KEEP(*(SORT(.init_array.*)))
        KEEP(*(.init_array*))
        PROVIDE_HIDDEN(__init_array_end = .);
    } > FLASH

    .fini_array (READONLY) :
    {
        PROVIDE_HIDDEN(__fini_array_start = .);
        KEEP(*(SORT(.fini_array.*)))
        KEEP(*(.fini_array*))
        PROVIDE_HIDDEN(__fini_array_end = .);
    } > FLASH

    /* Initialisierte Daten: liegen im Flash, werden beim Start nach RAM kopiert */
    _sidata = LOADADDR(.data);

    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data)
        *(.data*)
        *(.ramfunc*)          /* Flash loeschen und programmieren laeuft aus dem RAM */
        . = ALIGN(4);
        _edata = .;
    } > RAM AT> FLASH

    /* Nullinitialisierte Daten */
    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        __bss_start__ = _sbss;
        *(.bss)
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
        __bss_end__ = _ebss;
    } > RAM

    _end = .;
    end = _end;

    /* Oberes RAM-Ende ist Stack-Beginn (wächst nach unten) */
    _estack = ORIGIN(RAM) + LENGTH(RAM);

    /* Build bricht ab, wenn statische Daten plus Stack-Reserve nicht ins RAM passen */
    ASSERT(_ebss + _stack_reserve <= _estack, "RAM overflow: static data plus stack reserve do not fit into 128 KB")

    /* Ab 0x08040000 liegen Chipfirmware (Sektoren 6 und 7) und ab 0x080C0000 die Konfiguration (10 und 11) */
    ASSERT(LOADADDR(.data) + SIZEOF(.data) <= 0x08040000, "image reaches the WLAN blob area at 0x08040000")

    /DISCARD/ :
    {
        libc.a ( * )
        libm.a ( * )
        libgcc.a ( * )
    }
}
