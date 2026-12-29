/* BreadSurf 64 40-Column / C128 VDC PRG linker script (KERNAL banked out: $01=$35).
 *
 * Keeps .basic_header, .text, .rodata, and .data in low RAM ($0801-$BFFF,
 * max 47,103 B), leaving $C000-$C8FF (2,304 B) for BREADSURF.CFG, COOKIES.DAT,
 * & CSS.OVL/JS.OVL staging and $C900-$CDFF (1,280 B) for the C soft stack below
 * the $CE00 chain-load / REU overlay trampolines. Places .bss and .noinit
 * (NOLOAD) in the 8 KiB RAM underneath KERNAL ROM ($E000-$FFF9, max 8,186 B),
 * preserving $FFFA-$FFFF.
 */

__basic_zp_start = 0x0002;
__basic_zp_end = 0x0090;
__rc0 = __basic_zp_start;
INCLUDE imag-regs.ld
__basic_zp_size = __basic_zp_end - __basic_zp_start;

MEMORY {
    zp (rw)    : ORIGIN = __rc31 + 1, LENGTH = __basic_zp_end - (__rc31 + 1)
    ram (rwx)  : ORIGIN = 0x0801, LENGTH = 0xB8FF
    hiram (rw) : ORIGIN = 0xE000, LENGTH = 0x1FFA
}

INPUT(basic-header.o)
INPUT(unmap-basic.o)

REGION_ALIAS("c_readonly", ram)
REGION_ALIAS("c_writeable", hiram)

SECTIONS {
    .basic_header : { *(.basic_header) } > ram
    INCLUDE zp.ld
    INCLUDE text.ld
    INCLUDE rodata.ld
    .data : { INCLUDE data-sections.ld } > ram
    INCLUDE data-symbols.ld
    INCLUDE bss.ld
    INCLUDE noinit.ld
}

/* Soft stack top safely below $CE00-$CE7F chain-load trampoline. */
__stack = 0xCE00;

OUTPUT_FORMAT {
    SHORT(ORIGIN(ram))
    TRIM(ram)
}
