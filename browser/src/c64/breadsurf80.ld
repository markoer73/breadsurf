/* BreadSurf 64 80-Column Hi-Res PRG linker script (VIC-II Bank 3).
 *
 * Reserves $C800-$CBFF (Screen RAM + Sprite pointers), $CC00-$CDFF
 * (Sprites 0-7), $CE00-$CE7F (chain-load trampoline), and $E000-$FF3F
 * (320x200 Hi-Res Bitmap RAM under KERNAL ROM).
 */

__basic_zp_start = 0x0002;
__basic_zp_end = 0x0090;

MEMORY {
    ram (rw) : ORIGIN = 0x0801, LENGTH = 0xBFFF
}

INCLUDE commodore.ld

INPUT(unmap-basic.o)

/* Set soft stack top just below VIC-II Bank 3 Screen RAM at $C800. */
__stack = 0xC800;

/* Fixed-RAM scratch/buffer symbols (avoids LLVM inttoptr code bloat).
 * Note: $02AA-$02CF is intentionally untouched (C128 vectors).
 * $0340-$038F (80 B) is idle Datasette buffer on 80-col (Sprite 0 is at $CC00).
 * $0400-$07FF (1,024 B) is idle Bank 0 Screen RAM (VIC-II uses Bank 3).
 * $CE80-$CFFF (384 B) is unused Bank 3 tail above $CE00-$CE7F trampoline.
 */
g_clip_buf     = 0x0200; /*  88 B ($0200-$0257, idle BASIC line buffer) */
g_cache_meta   = 0x0340;
g_tx_buf       = 0x0400; /* 256 B ($0400-$04FF, BS_TX_MTU=256 on 80-col) */
g_fetch_parser = 0x0500; /* 227 B ($0500-$05E2) */
g_fetch        = 0x05E3; /*  14 B ($05E3-$05F0) */
g_mouse        = 0x05F1; /*  15 B ($05F1-$05FF) */
g_rx_buf       = 0x0600; /* 512 B ($0600-$07FF) */
g_http_buf   = 0xCE80;
g_line       = 0xCE80; /*  96 B ($CE80-$CEDF), shares g_http_buf (mutually exclusive) */
g_addr_buf   = 0xCEE0; /*  95 B ($CEE0-$CF3E), disjoint from g_line & g_ascii_path */
g_ascii_path = 0xCF40;
g_href_tmp   = 0xCF40;
g_ascii_host = 0xCFA0;
g_fetch_err  = 0xCFE0;

OUTPUT_FORMAT {
    SHORT(ORIGIN(ram))
    TRIM(ram)
}
