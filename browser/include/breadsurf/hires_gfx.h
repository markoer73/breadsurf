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
 * @file hires_gfx.h
 * @brief Portable VIC-II Bank 3 Hi-Res Bitmap (320x200, 80-col 4x8 font),
 *        per-cell FG+BG attribute, dual vertical/horizontal scroll controller,
 *        inline sprite manager (Sprites 2-7), and raster-split Koala planner.
 */

#ifndef BREADSURF_HIRES_GFX_H
#define BREADSURF_HIRES_GFX_H

#include "breadsurf/tabs.h"
#include "breadsurf/web_client.h"

#include <stdint.h>

/* VIC-II Bank 3 ($C000-$FFFF) memory map constants for BREADSURF80. */
#define BS_HIRES_SCREEN_RAM         0xC800u
#define BS_HIRES_SPRITE_PTRS        0xCBF8u
#define BS_HIRES_SPRITE_RAM         0xCC00u
#define BS_HIRES_BITMAP_RAM         0xE000u
#define BS_HIRES_SPR0_PTR           48u
#define BS_HIRES_SPR1_PTR           49u
#define BS_HIRES_INLINE_SPR_BASE_PTR 50u
#define BS_HIRES_INLINE_SPR_MAX     6u

/* Bitmap & attribute constants. */
#define BS_HIRES_COLS               80u
#define BS_HIRES_ROWS               25u
#define BS_HIRES_CELLS_PER_ROW      40u
#define BS_HIRES_BITMAP_BYTES       8000u
#define BS_HIRES_SCREEN_BYTES       1000u

/* Koala Painter multicolor image & raster-split budget (DESIGN.md Sec. 5). */
#define BS_KOALA_BYTES              10003u
#define BS_KOALA_MAX_SPLITS         4u

/* Viewport row counts for vertical scroll modes. */
#define BS_SCROLL_STD_ROWS          23u
#define BS_SCROLL_SMOOTH_ROWS       20u

/* Sprite 1 scrollbar thumb vertical range in VIC-II coordinates. */
#define BS_SCROLL_THUMB_MIN_Y       66u
#define BS_SCROLL_THUMB_MAX_Y       234u

/* Valid VIC-II raster split line bounds (visible display area). */
#define BS_RASTER_MIN_LINE          50u
#define BS_RASTER_MAX_LINE          249u

/** @brief Dual vertical (Standard/Smooth) and horizontal (Wrap/Scroll) state. */
typedef struct {
  bs_scroll_mode_t mode;
  uint8_t horiz_scroll;   /**< 0 = word-wrap, 1 = horizontal scroll + bar row. */
  uint16_t top_row;       /**< First visible document row. */
  uint8_t yscroll_px;     /**< Fine hardware vertical scroll (0..7). */
  uint8_t left_col;       /**< First visible horizontal character column. */
  uint8_t xscroll_px;     /**< Fine hardware horizontal scroll (0..7). */
  uint16_t total_rows;    /**< Total document rows. */
  uint8_t total_cols;     /**< Total document columns (logical width). */
} bs_scroll_state_t;

/** @brief Single inline image sprite slot (mapped to VIC-II Sprites 2..7). */
typedef struct {
  uint8_t active;
  uint16_t doc_row;
  uint16_t x_px;
  uint8_t color;
  uint8_t pixels[63];
} bs_sprite_slot_t;

/** @brief Hardware-independent manager for inline image Sprites 2..7. */
typedef struct {
  uint8_t hidden;
  bs_sprite_slot_t slots[BS_HIRES_INLINE_SPR_MAX];
} bs_sprite_mgr_t;

/** @brief Inline Koala Painter multicolor image band anchored to a doc row. */
typedef struct {
  uint16_t doc_row;
  uint8_t height_rows;
  uint8_t bg_color;
} bs_koala_band_t;

/** @brief Planned VIC-II raster-split entry for one visible frame. */
typedef struct {
  uint8_t start_raster;
  uint8_t end_raster;
  uint8_t bg_color;
  uint8_t band_index;
} bs_koala_split_t;

/**
 * @brief Return 4-bit pixel row (bits 3..0, MSB = leftmost pixel) for an
 *        ASCII character inside the packed 384-byte 4x8 font (0x20..0x7F).
 */
uint8_t bs_font4x8_row(uint8_t ascii_ch, uint8_t row);

/**
 * @brief Apply 80-column 4x8 pixel transforms for inline HTML styles.
 *
 * - BS_STY_ITALIC: 1px top-right / bottom-left shear within the 4px nibble.
 * - BS_STY_UNDERLINE: fills bottom scanline (row 7) to 0x0F.
 * - BS_STY_STRIKE: fills mid scanline (row 3) to 0x0F.
 */
static inline uint8_t bs_hires_style_glyph_row(uint8_t bits, uint8_t row,
                                               uint8_t style) {
  if (style & BS_STY_ITALIC) {
    if (row < 3u) {
      bits = (uint8_t)(bits >> 1);
    } else if (row > 4u) {
      bits = (uint8_t)((bits << 1) & 0x0Fu);
    }
  }
  if ((style & BS_STY_UNDERLINE) && row == 7u) {
    bits = 0x0Fu;
  }
  if ((style & BS_STY_STRIKE) && row == 3u) {
    bits = 0x0Fu;
  }
  return bits;
}

/** @brief Encode Screen RAM Hi-Res color attribute byte: (fg << 4) | bg. */
uint8_t bs_hires_attr(uint8_t fg, uint8_t bg);

/**
 * @brief Encode Screen RAM color attribute with automatic contrast guard.
 *
 * Guarantees fg != bg (falls back to white on black, else black).
 */
uint8_t bs_hires_safe_attr(uint8_t fg, uint8_t bg);

/**
 * @brief Portable 80-column bitmap string blitter for host tests & previews.
 *
 * Writes high nibble for even @p col80 and low nibble for odd @p col80 without
 * disturbing the adjacent half-cell, and updates Screen RAM attribute bytes.
 */
void bs_hires_draw_str80_buf(uint8_t *bitmap_8k, uint8_t *screen_1k,
                             uint8_t col80, uint8_t row,
                             const char *ascii_str, uint8_t attr);

/** @brief Initialize dual scroll state with default Standard/Wrap geometry. */
void bs_scroll_init(bs_scroll_state_t *st, bs_scroll_mode_t mode,
                    uint16_t total_rows, uint8_t total_cols);

/** @brief Return effective visible viewport row count (subtracts horiz bar). */
uint8_t bs_scroll_viewport_rows(const bs_scroll_state_t *st);

/** @brief Return starting screen row of top chrome (0 Standard, 22 Smooth). */
uint8_t bs_scroll_chrome_top_row(const bs_scroll_state_t *st);

/**
 * @brief Step vertical scroll by @p delta_px pixels.
 *
 * In Smooth mode wraps yscroll_px across 0..7 and advances/rewinds top_row.
 * In Standard mode steps coarse top_row directly by sign(delta_px).
 * @return Non-zero if visible state changed (redraw needed).
 */
int8_t bs_scroll_step_y(bs_scroll_state_t *st, int8_t delta_px);

/**
 * @brief Step horizontal scroll by @p delta_px pixels (no-op in Wrap mode).
 *
 * @return Non-zero if visible state changed (redraw needed).
 */
int8_t bs_scroll_step_x(bs_scroll_state_t *st, int8_t delta_px);

/** @brief Compute VIC-II $D011 value (BMM=1, DEN=1, RSEL=1 Std / 0 Smooth). */
uint8_t bs_scroll_vic_d011(const bs_scroll_state_t *st);

/** @brief Compute VIC-II $D016 value (CSEL=1 Wrap / 0 Horiz Scroll + xscroll). */
uint8_t bs_scroll_vic_d016(const bs_scroll_state_t *st);

/** @brief Compute Sprite 1 scrollbar thumb Y position (66..234). */
uint8_t bs_scroll_thumb_y(const bs_scroll_state_t *st);

/** @brief Initialize inline image sprite manager (all 6 slots inactive). */
void bs_sprite_mgr_init(bs_sprite_mgr_t *mgr);

/**
 * @brief Load an inline image sprite into slot @p slot (0..5 -> Sprites 2..7).
 *
 * BTM-002 hardening: rejects slot >= 6, NULL data, or len not in {63, 64}.
 * @return 1 on success, 0 on rejected input.
 */
uint8_t bs_sprite_load_inline(bs_sprite_mgr_t *mgr, uint8_t slot,
                              uint16_t doc_row, uint16_t x_px, uint8_t color,
                              const uint8_t *data, uint16_t len);

/** @brief Temporarily hide or restore all inline sprites (e.g. context menu). */
void bs_sprite_set_hidden(bs_sprite_mgr_t *mgr, uint8_t hidden);

/**
 * @brief Compute per-frame VIC-II enable mask (bits 0..5 -> Sprites 2..7)
 *        and clipped screen coordinates for all inline sprites.
 */
void bs_sprite_layout_frame(const bs_sprite_mgr_t *mgr,
                            const bs_scroll_state_t *scroll,
                            uint8_t *out_enable_mask,
                            uint16_t out_x[BS_HIRES_INLINE_SPR_MAX],
                            uint8_t out_y[BS_HIRES_INLINE_SPR_MAX]);

/**
 * @brief Validate a Koala Painter multicolor image payload (BTM-002).
 *
 * Requires non-NULL @p data and exact byte length BS_KOALA_BYTES (10003).
 */
uint8_t bs_koala_validate_image(const uint8_t *data, uint16_t len);

/**
 * @brief Plan up to BS_KOALA_MAX_SPLITS (4) visible raster-split bands.
 *
 * Shifts raster positions by scroll->top_row and scroll->yscroll_px and clips
 * bands outside the visible raster window [50..249].
 * @return Number of planned splits written to @p out_splits.
 */
uint8_t bs_koala_plan_splits(const bs_koala_band_t *bands, uint8_t count,
                             const bs_scroll_state_t *scroll,
                             bs_koala_split_t *out_splits,
                             uint8_t max_splits);

#endif /* BREADSURF_HIRES_GFX_H */
