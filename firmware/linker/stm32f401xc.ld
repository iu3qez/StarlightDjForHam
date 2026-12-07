/*
 * Linker script for the STM32F401RC: 256 KB flash, 64 KB SRAM (KTD5).
 * Only the first 64 KB of flash are used: the image and the setting sector.
 * The same image also fits the RE part (512 KB flash, 96 KB SRAM).
 * Symbol names match startup_stm32f401xc.s from cmsis-device-f4:
 * _sidata, _sdata, _edata, _sbss, _ebss, _estack.
 */

ENTRY(Reset_Handler)

/*
 * FLASH is sectors 0-2 (3 x 16 KB). Sector 3 is SETTINGS, the night light
 * record log written by firmware/src/flash_store.c. An image that grows past
 * 48 KB fails the link instead of overlapping it. Sectors 4 and up stay
 * unused.
 */
MEMORY
{
    FLASH    (rx)  : ORIGIN = 0x08000000, LENGTH = 48K
    SETTINGS (r)   : ORIGIN = 0x0800C000, LENGTH = 16K
    RAM      (rwx) : ORIGIN = 0x20000000, LENGTH = 64K
}

__settings_start = ORIGIN(SETTINGS);
__settings_end   = ORIGIN(SETTINGS) + LENGTH(SETTINGS);

/*
 * Explicit program headers. Without them, the writable .init_array and
 * .fini_array input sections make the flash segment RWX and ld warns.
 * FLAGS: 4 = R, 2 = W, 1 = X.
 */
PHDRS
{
    flash PT_LOAD FLAGS(5);
    ram   PT_LOAD FLAGS(6);
}

/* Initial stack pointer: the end of RAM. The stack grows down. */
_estack = ORIGIN(RAM) + LENGTH(RAM);

/* Minimum free space the link must leave for heap and stack. */
_Min_Heap_Size  = 0x200;
_Min_Stack_Size = 0x800;

SECTIONS
{
    /* The vector table must sit at the start of flash. */
    .isr_vector :
    {
        . = ALIGN(4);
        KEEP(*(.isr_vector))
        . = ALIGN(4);
    } > FLASH :flash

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
        _etext = .;
    } > FLASH

    .rodata :
    {
        . = ALIGN(4);
        *(.rodata)
        *(.rodata*)
        . = ALIGN(4);
    } > FLASH

    .ARM.extab :
    {
        *(.ARM.extab* .gnu.linkonce.armextab.*)
    } > FLASH

    .ARM.exidx :
    {
        __exidx_start = .;
        *(.ARM.exidx* .gnu.linkonce.armexidx.*)
        __exidx_end = .;
    } > FLASH

    /* Constructor and destructor tables walked by __libc_init_array. */
    .preinit_array :
    {
        PROVIDE_HIDDEN(__preinit_array_start = .);
        KEEP(*(.preinit_array*))
        PROVIDE_HIDDEN(__preinit_array_end = .);
    } > FLASH

    .init_array :
    {
        PROVIDE_HIDDEN(__init_array_start = .);
        KEEP(*(SORT(.init_array.*)))
        KEEP(*(.init_array*))
        PROVIDE_HIDDEN(__init_array_end = .);
    } > FLASH

    .fini_array :
    {
        PROVIDE_HIDDEN(__fini_array_start = .);
        KEEP(*(SORT(.fini_array.*)))
        KEEP(*(.fini_array*))
        PROVIDE_HIDDEN(__fini_array_end = .);
    } > FLASH

    /* Load address of .data in flash, copied to RAM by Reset_Handler. */
    _sidata = LOADADDR(.data);

    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data)
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT > FLASH :ram

    /* Zeroed by Reset_Handler. */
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

    /* Fails the link if heap plus stack no longer fit after .data and .bss. */
    ._user_heap_stack (NOLOAD) :
    {
        . = ALIGN(8);
        PROVIDE(end = .);
        PROVIDE(_end = .);
        . = . + _Min_Heap_Size;
        . = . + _Min_Stack_Size;
        . = ALIGN(8);
    } > RAM

    .ARM.attributes 0 : { *(.ARM.attributes) }
}
