/*
 * BreadSurf 64 - Standalone C64/C128/GEOS Tabbed Network Browser
 *
 * Copyright (c) 2026, Marco Ermini <marco.ermini.dr@ieee.org>
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/**
 * @file c128_vdc.h
 * @brief Pure decision helpers for the Commodore 128 VDC (MOS 8563/8568)
 *        display edition, boot target selection, and BREADSURF.CFG display
 *        mode validation.
 */

#ifndef BREADSURF_C128_VDC_H
#define BREADSURF_C128_VDC_H

#include <stdint.h>

/* Display edition identifiers persisted in BREADSURF.CFG `cols`. */
#define BS_COLS_40  40u
#define BS_COLS_80  80u
#define BS_COLS_VDC 128u

/* VDC bitmap display modes persisted in BREADSURF.CFG `vdc_mode`. */
#define BS_VDC_MODE_AUTO      0u
#define BS_VDC_MODE_640X200   1u
#define BS_VDC_MODE_640X400I  2u
#define BS_VDC_MODE_DEFAULT   BS_VDC_MODE_AUTO

/* Installed VDC VRAM sizes (KiB). */
#define BS_VDC_VRAM_16K 16u
#define BS_VDC_VRAM_64K 64u

/* Number of VDC internal registers (R0..R37). */
#define BS_VDC_REG_COUNT 38u

/* Hardware VDC (R25 attribute / R9 glyph) text attribute bit flags. */
#define BS_VDC_ATTR_BLINK       0x10u
#define BS_VDC_ATTR_UNDERLINE   0x20u
#define BS_VDC_ATTR_REVERSE     0x40u
#define BS_VDC_ATTR_ALT_CHARSET 0x80u

/* Bootable BreadSurf edition targets. */
typedef enum {
  BS_BOOT_TARGET_40 = 0,
  BS_BOOT_TARGET_80 = 1,
  BS_BOOT_TARGET_128 = 2
} bs_boot_target_t;

/** @brief Return 1 if @p mode is a supported VDC display mode. */
uint8_t bs_vdc_mode_valid(uint8_t mode);

/** @brief Cycle AUTO -> 640x200 -> 640x400i -> AUTO (invalid -> AUTO). */
uint8_t bs_vdc_mode_cycle(uint8_t mode);

/** @brief Return the compact UI label for @p mode. */
const char *bs_vdc_mode_name(uint8_t mode);

/** @brief Decode VDC R28 bit 4 (64K addressing enable) into a VRAM size. */
uint8_t bs_vdc_vram_kb_from_r28(uint8_t r28);

/** @brief Decode VRAM size from a wrap-probe result (1 = $4000 aliases). */
uint8_t bs_vdc_vram_kb_from_probe(uint8_t aliased_at_16k);

/**
 * @brief Validate a two-register VDC read-back probe.
 *
 * The probe writes distinct values to R18 ($5A) and R19 ($A5), then reads
 * both back. A genuine VDC retains both; open bus or a SID mirror echoes the
 * last written value, so both reads can never be 0x5A and 0xA5 at once.
 */
uint8_t bs_vdc_probe_is_vdc(uint8_t r18, uint8_t r19);

/**
 * @brief Fill @p regs with the PAL 80x25 VDC text-mode init table.
 *
 * Screen at VRAM $0000, attributes at $0800, chargen at $2000 (16K map).
 */
void bs_vdc_text_init_regs(uint8_t regs[BS_VDC_REG_COUNT]);

/**
 * @brief Fill @p regs with either 80x25 progressive or 80x50 interlaced
 *        (R8=$03, R6=50, screen $0000, attrs $1000, 64K VRAM) VDC text init.
 */
void bs_vdc_text_init_regs_mode(uint8_t regs[BS_VDC_REG_COUNT],
                                uint8_t interlaced_80x50);

/**
 * @brief Validate a 6-byte "VDC1" binary image header (BTM-002 fail-closed).
 *
 * Accepts only magic "VDC1", flags in {0x01 (640x200), 0x03 (640x400i)},
 * and bg_rgbi in 0..15.
 */
uint8_t bs_vdc_image_validate_header(const uint8_t *hdr, uint16_t len,
                                     uint8_t *out_flags, uint8_t *out_bg);

/**
 * @brief Fill @p regs with the VDC bitmap-mode init table.
 *
 * @param resolved_mode BS_VDC_MODE_640X200 or BS_VDC_MODE_640X400I.
 * @param vram_kb BS_VDC_VRAM_16K (mono) or BS_VDC_VRAM_64K (16-color attrs).
 */
void bs_vdc_bitmap_init_regs(uint8_t regs[BS_VDC_REG_COUNT],
                             uint8_t resolved_mode, uint8_t vram_kb);

/**
 * @brief Resolve the configured VDC bitmap mode against detected VRAM.
 *
 * AUTO selects 640x400i on 64 KiB DCR VRAM and 640x200 on 16 KiB VRAM.
 * An explicit 640x400i request on 16 KiB VRAM fails safe to 640x200.
 */
uint8_t bs_vdc_resolve_mode(uint8_t cfg_mode, uint8_t vram_kb);

/** @brief Return the VDC R8 value (interlace sync+video) for @p mode. */
uint8_t bs_vdc_r8_for_mode(uint8_t mode);

/** @brief Map a VIC-II/C64 color nibble (0..15) to a VDC RGBI color index. */
uint8_t bs_vdc_color_to_rgbi(uint8_t c64_color);

/** @brief Compose a VDC text attribute byte from RGBI foreground and flags. */
uint8_t bs_vdc_attr_byte(uint8_t c64_color, uint8_t flags);

/**
 * @brief Encode one ASCII character into a VDC text cell.
 *
 * Returns the 8-bit VDC screen code for @p ascii_ch and writes the matching
 * attribute byte (RGBI foreground, flags, alternate charset as required for
 * lowercase) to @p out_attr when non-NULL. Non-printable bytes become spaces.
 */
uint8_t bs_vdc_encode_text_cell(uint8_t ascii_ch, uint8_t c64_color,
                                uint8_t flags, uint8_t *out_attr);

/**
 * @brief Validate a 256-byte C128 Track 1 Sector 0 "CBM" boot sector.
 *
 * Enforces "CBM" magic, load_bank <= 1, extra_sectors <= 64, NUL-terminated
 * boot message & filename, and valid code entry offset < 256.
 */
uint8_t bs_c128_boot_sector_validate(const uint8_t sec[256],
                                     char *out_name, uint8_t name_max);

/** @brief Return 1 if display @p cols is usable on the current hardware. */
uint8_t bs_display_cols_supported(uint8_t cols, uint8_t vdc_available);

/** @brief Cycle the offered display edition (40/80/128 when VDC present). */
uint8_t bs_display_cols_cycle(uint8_t cols, uint8_t vdc_available);

/** @brief Choose the boot-friendly edition for @p cols on current hardware. */
bs_boot_target_t bs_boot_target_for_cols(uint8_t cols, uint8_t vdc_available);

/** @brief Return the PRG file name for @p target. */
const char *bs_boot_target_name(bs_boot_target_t target);

/**
 * @brief Map logical mouse coordinates (0..319 x 0..199) to a VDC text cell
 *        offset (0..1999 for 80x25 or 0..3999 for 80x50 interlaced).
 */
uint16_t bs_vdc_cursor_cell(uint16_t mouse_x, uint16_t mouse_y,
                            uint8_t vdc_rows);

/**
 * @brief Encode VDC Register 10 (cursor mode + start scanline) for a BreadSurf
 *        cursor mode (arrow = solid block, loading = fast blink, busy = slow
 *        lower-half block).
 */
uint8_t bs_vdc_cursor_r10(uint8_t cursor_mode);

#endif /* BREADSURF_C128_VDC_H */
