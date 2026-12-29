/* BreadSurf 64 WEB.OVL overlay linker script ($6800-$87FF, max 8,180 B raw). */

__rc0 = 0x0002;
INCLUDE imag-regs.ld

MEMORY {
    zp (rw)   : ORIGIN = 0x0022, LENGTH = 0x006E
    ovl (rwx) : ORIGIN = 0x6800, LENGTH = 0x1FF4
}

SECTIONS {
    .zp (NOLOAD) : {
        *(.zp*)
    } > zp
    .text : {
        KEEP(*(.ovl_header))
        *(.text*)
        *(.rodata*)
        *(.data*)
    } > ovl
    .bss (NOLOAD) : {
        *(.bss*)
        *(.noinit*)
    } > ovl
    /DISCARD/ : {
        *(.comment*)
        *(.note*)
        *(.eh_frame*)
        *(.llvm_sympart*)
    }
}

OUTPUT_FORMAT {
    TRIM(ovl)
}
