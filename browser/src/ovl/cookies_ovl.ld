/* BreadSurf 64 COOKIES.OVL overlay linker script ($D000-$D5EF, max 1,520 B).
 * Executes in RAM underneath I/O ($01=$34) directly adjacent to the
 * 2,048 B Cookie & Client-Storage Vault at $D600-$DDFF.
 */

__rc0 = 0x0002;
INCLUDE imag-regs.ld

/* Fixed 1-byte FIFO eviction cursor in RAM under I/O (0 B low-RAM .bss). */
g_ck_evict = 0xD5FF;

MEMORY {
    ovl (rwx) : ORIGIN = 0xD000, LENGTH = 0x05F0
}

SECTIONS {
    .text : {
        KEEP(*(.ovl_header))
        *(.text*)
        *(.rodata*)
        *(.data*)
    } > ovl
    /DISCARD/ : {
        *(.bss*)
        *(.noinit*)
        *(.comment*)
        *(.note*)
        *(.eh_frame*)
        *(.llvm_sympart*)
    }
}

OUTPUT_FORMAT {
    TRIM(ovl)
}
