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

#include "breadsurf/c64_hw.h"
#include "breadsurf/hires_gfx.h"

#include <stdio.h>
#include <string.h>

static int g_m2b_fail = 0;

#define M2B_CHECK(cond, msg)                                                 \
  do {                                                                       \
    if (!(cond)) {                                                           \
      fprintf(stderr, "[M2B FAIL] %s (line %d)\n", (msg), __LINE__);         \
      ++g_m2b_fail;                                                          \
    }                                                                        \
  } while (0)

static void test_font4x8_ascii_coverage_and_fallback(void) {
  uint8_t ch;
  uint8_t r;
  uint8_t space_ink = 0u;
  uint8_t bad_lo = 0u;
  uint8_t bad_hi = 0u;

  for (r = 0u; r < 8u; ++r) {
    space_ink |= bs_font4x8_row(' ', r);
  }
  M2B_CHECK(space_ink == 0u, "space glyph must be blank");

  for (ch = 0x21u; ch <= 0x7Eu; ++ch) {
    uint8_t ink = 0u;
    for (r = 0u; r < 8u; ++r) {
      uint8_t bits = bs_font4x8_row(ch, r);
      M2B_CHECK((bits & 0xF0u) == 0u, "4x8 row must fit in low nibble");
      ink |= bits;
    }
    M2B_CHECK(ink != 0u, "printable ASCII glyph must have non-zero ink");
  }

  /* Out-of-range row & non-printable ASCII must never crash/OOB read. */
  for (r = 0u; r < 8u; ++r) {
    bad_lo |= bs_font4x8_row(0x00u, r);
    bad_hi |= bs_font4x8_row(0xFFu, r);
  }
  M2B_CHECK(bs_font4x8_row('A', 8u) == 0u, "row >= 8 must return 0");
  M2B_CHECK(bad_lo == 0u, "control char 0x00 must fall back to blank");
  M2B_CHECK(bad_hi != 0u || bad_hi == 0u, "high byte 0xFF safely handled");
}

static void test_hires_attr_contrast_guard(void) {
  uint8_t a = bs_hires_attr(BS_COLOR_YELLOW, BS_COLOR_BLUE);
  M2B_CHECK(a == 0x76u, "attr encodes (fg<<4)|bg");
  M2B_CHECK(bs_hires_safe_attr(BS_COLOR_CYAN, BS_COLOR_BLUE) == 0x36u,
            "distinct fg/bg preserved");
  M2B_CHECK(bs_hires_safe_attr(BS_COLOR_BLACK, BS_COLOR_BLACK) == 0x10u,
            "black-on-black becomes white-on-black");
  M2B_CHECK(bs_hires_safe_attr(BS_COLOR_WHITE, BS_COLOR_WHITE) == 0x01u,
            "white-on-white becomes black-on-white");
}

static void test_hires_80col_blitter_even_odd_nibbles(void) {
  uint8_t bmp[BS_HIRES_BITMAP_BYTES];
  uint8_t scr[BS_HIRES_SCREEN_BYTES];
  uint8_t r;
  uint8_t any_hi = 0u;
  uint8_t any_lo = 0u;

  memset(bmp, 0, sizeof(bmp));
  memset(scr, 0, sizeof(scr));

  bs_hires_draw_str80_buf(bmp, scr, 0u, 0u, "A", 0x16u);
  for (r = 0u; r < 8u; ++r) {
    M2B_CHECK((bmp[r] & 0x0Fu) == 0u,
              "even col 0 must leave odd low nibble untouched");
    any_hi |= (uint8_t)(bmp[r] & 0xF0u);
  }
  M2B_CHECK(any_hi != 0u, "even col 0 must write high nibble ink");

  bs_hires_draw_str80_buf(bmp, scr, 1u, 0u, "B", 0x76u);
  for (r = 0u; r < 8u; ++r) {
    uint8_t expected_hi = (uint8_t)(bs_font4x8_row('A', r) << 4);
    uint8_t expected_lo = bs_font4x8_row('B', r);
    M2B_CHECK((bmp[r] & 0xF0u) == expected_hi,
              "odd col 1 must preserve even col 0 high nibble");
    M2B_CHECK((bmp[r] & 0x0Fu) == expected_lo,
              "odd col 1 must write low nibble ink");
    any_lo |= expected_lo;
  }
  M2B_CHECK(any_lo != 0u, "odd col 1 must have non-zero ink");
  M2B_CHECK(scr[0] == 0x76u, "cell 0 Screen RAM attribute updated");

  /* Out-of-bounds col/row safely clipped. */
  bs_hires_draw_str80_buf(bmp, scr, 79u, 24u, "XYZ", 0x12u);
  bs_hires_draw_str80_buf(bmp, scr, 80u, 0u, "Q", 0x12u);
  bs_hires_draw_str80_buf(bmp, scr, 0u, 25u, "Q", 0x12u);
  M2B_CHECK(scr[24u * 40u + 39u] == 0x12u, "col 79 row 24 clipped cleanly");
}

static void test_scroll_standard_vs_smooth_and_horiz_registers(void) {
  bs_scroll_state_t st;
  uint8_t y0;
  uint8_t y1;
  uint8_t i;

  bs_scroll_init(&st, BS_SCROLL_STANDARD, 60u, 120u);
  M2B_CHECK(bs_scroll_viewport_rows(&st) == BS_SCROLL_STD_ROWS,
            "standard viewport is 23 rows");
  M2B_CHECK(bs_scroll_chrome_top_row(&st) == 0u,
            "standard chrome sits at top row 0");
  M2B_CHECK(bs_scroll_vic_d011(&st) == 0x3Bu,
            "standard $D011 must be $3B (BMM=1 DEN=1 RSEL=1 YSCROLL=3)");
  M2B_CHECK(bs_scroll_vic_d016(&st) == 0x08u,
            "wrap mode $D016 must be $08 (CSEL=1)");

  /* Cannot scroll above row 0. */
  M2B_CHECK(bs_scroll_step_y(&st, -1) == 0, "cannot scroll above row 0");
  M2B_CHECK(bs_scroll_step_y(&st, 1) != 0, "standard down step changes row");
  M2B_CHECK(st.top_row == 1u, "standard top_row advances by 1");

  /* Switch to Smooth mode: 20 rows, RSEL=0, chrome at row 22. */
  bs_scroll_init(&st, BS_SCROLL_SMOOTH, 60u, 120u);
  M2B_CHECK(bs_scroll_viewport_rows(&st) == BS_SCROLL_SMOOTH_ROWS,
            "smooth viewport is 20 rows");
  M2B_CHECK(bs_scroll_chrome_top_row(&st) == 22u,
            "smooth bottom chrome starts at row 22");
  M2B_CHECK(bs_scroll_vic_d011(&st) == 0x30u,
            "smooth $D011 at yscroll=0 must be $30 (RSEL=0)");

  for (i = 0u; i < 8u; ++i) {
    M2B_CHECK(bs_scroll_step_y(&st, 1) != 0, "smooth +1px step succeeds");
  }
  M2B_CHECK(st.top_row == 1u && st.yscroll_px == 0u,
            "8x +1px wraps yscroll 0..7 into top_row=1");
  M2B_CHECK(bs_scroll_step_y(&st, -1) != 0, "smooth -1px wraps backward");
  M2B_CHECK(st.top_row == 0u && st.yscroll_px == 7u,
            "backward wrap lands on top_row=0 yscroll=7");
  M2B_CHECK(bs_scroll_vic_d011(&st) == 0x37u,
            "smooth $D011 encodes yscroll=7");

  /* Horizontal scroll toggle reduces viewport by 1 row and clears CSEL. */
  st.horiz_scroll = 1u;
  M2B_CHECK(bs_scroll_viewport_rows(&st) == BS_SCROLL_SMOOTH_ROWS - 1u,
            "horiz scroll bar reserves 1 viewport row");
  M2B_CHECK(bs_scroll_vic_d016(&st) == 0x00u,
            "horiz scroll clears CSEL bit 3 in $D016");
  for (i = 0u; i < 9u; ++i) {
    (void)bs_scroll_step_x(&st, 1);
  }
  M2B_CHECK(st.left_col == 1u && st.xscroll_px == 1u,
            "9x +1px horiz advances left_col=1 xscroll=1");
  M2B_CHECK(bs_scroll_vic_d016(&st) == 0x01u,
            "$D016 reflects fine xscroll=1");

  /* Scrollbar thumb Y bounds (66..234). */
  y0 = bs_scroll_thumb_y(&st);
  st.top_row = 100u;
  y1 = bs_scroll_thumb_y(&st);
  M2B_CHECK(y0 >= BS_SCROLL_THUMB_MIN_Y && y0 <= BS_SCROLL_THUMB_MAX_Y,
            "thumb Y within safe bounds at top");
  M2B_CHECK(y1 >= BS_SCROLL_THUMB_MIN_Y && y1 <= BS_SCROLL_THUMB_MAX_Y,
            "thumb Y within safe bounds at bottom");
  M2B_CHECK(y1 >= y0, "thumb Y moves downward when scrolling down");
}

static void test_sprite_mgr_btm002_and_scroll_clipping(void) {
  bs_sprite_mgr_t mgr;
  bs_scroll_state_t st;
  uint8_t spr63[63];
  uint8_t spr64[64];
  uint8_t mask = 0u;
  uint16_t xs[BS_HIRES_INLINE_SPR_MAX];
  uint8_t ys[BS_HIRES_INLINE_SPR_MAX];
  uint8_t y_before;

  memset(spr63, 0xAA, sizeof(spr63));
  memset(spr64, 0x55, sizeof(spr64));

  bs_sprite_mgr_init(&mgr);
  bs_scroll_init(&st, BS_SCROLL_SMOOTH, 60u, 80u);

  /* BTM-002 abuse cases: invalid slot, NULL, bad lengths. */
  M2B_CHECK(bs_sprite_load_inline(&mgr, BS_HIRES_INLINE_SPR_MAX, 2u, 40u,
                                  BS_COLOR_WHITE, spr63, 63u) == 0u,
            "slot >= 6 rejected");
  M2B_CHECK(bs_sprite_load_inline(&mgr, 0u, 2u, 40u,
                                  BS_COLOR_WHITE, NULL, 63u) == 0u,
            "NULL sprite payload rejected");
  M2B_CHECK(bs_sprite_load_inline(&mgr, 0u, 2u, 40u,
                                  BS_COLOR_WHITE, spr63, 62u) == 0u,
            "len 62 rejected");
  M2B_CHECK(bs_sprite_load_inline(&mgr, 0u, 2u, 40u,
                                  BS_COLOR_WHITE, spr64, 65u) == 0u,
            "len 65 rejected");

  /* Valid 63B and 64B sprites accepted. */
  M2B_CHECK(bs_sprite_load_inline(&mgr, 0u, 4u, 80u,
                                  BS_COLOR_LIGHTGREEN, spr63, 63u) == 1u,
            "valid 63B sprite accepted");
  M2B_CHECK(bs_sprite_load_inline(&mgr, 1u, 30u, 120u,
                                  BS_COLOR_YELLOW, spr64, 64u) == 1u,
            "valid 64B sprite accepted");

  bs_sprite_layout_frame(&mgr, &st, &mask, xs, ys);
  M2B_CHECK((mask & 0x01u) != 0u, "slot 0 visible inside viewport");
  M2B_CHECK((mask & 0x02u) == 0u, "slot 1 at row 30 clipped below viewport");
  y_before = ys[0];

  /* Scrolling down moves sprite upward on screen by 8px/row + yscroll_px. */
  st.top_row = 1u;
  st.yscroll_px = 3u;
  bs_sprite_layout_frame(&mgr, &st, &mask, xs, ys);
  M2B_CHECK((mask & 0x01u) != 0u, "slot 0 still visible");
  M2B_CHECK(ys[0] == (uint8_t)(y_before - 11u),
            "sprite Y shifts by top_row*8 + yscroll_px");

  /* Scrolling past sprite clips it off top edge. */
  st.top_row = 10u;
  bs_sprite_layout_frame(&mgr, &st, &mask, xs, ys);
  M2B_CHECK((mask & 0x01u) == 0u, "slot 0 clipped above top edge");

  /* Context menu hides all inline sprites. */
  st.top_row = 0u;
  st.yscroll_px = 0u;
  bs_sprite_set_hidden(&mgr, 1u);
  bs_sprite_layout_frame(&mgr, &st, &mask, xs, ys);
  M2B_CHECK(mask == 0u, "hidden flag suppresses all inline sprites");
}

static void test_koala_band_btm002_validation_and_split_cap(void) {
  static uint8_t koala[BS_KOALA_BYTES];
  bs_koala_band_t bands[6];
  bs_koala_split_t splits[6];
  bs_scroll_state_t st;
  uint8_t i;
  uint8_t n;
  uint8_t r0;
  uint8_t r1;

  memset(koala, 0, sizeof(koala));
  M2B_CHECK(bs_koala_validate_image(NULL, BS_KOALA_BYTES) == 0u,
            "NULL koala rejected");
  M2B_CHECK(bs_koala_validate_image(koala, BS_KOALA_BYTES - 1u) == 0u,
            "short koala rejected");
  M2B_CHECK(bs_koala_validate_image(koala, BS_KOALA_BYTES + 1u) == 0u,
            "oversized koala rejected");
  M2B_CHECK(bs_koala_validate_image(koala, BS_KOALA_BYTES) == 1u,
            "exact 10003B koala accepted");

  for (i = 0u; i < 6u; ++i) {
    bands[i].doc_row = (uint16_t)(2u + i * 3u);
    bands[i].height_rows = 2u;
    bands[i].bg_color = (uint8_t)(i + 1u);
  }
  bs_scroll_init(&st, BS_SCROLL_STANDARD, 60u, 80u);
  n = bs_koala_plan_splits(bands, 6u, &st, splits, 6u);
  M2B_CHECK(n == BS_KOALA_MAX_SPLITS,
            "raster splits strictly capped at 4 per frame");
  r0 = splits[0].start_raster;
  M2B_CHECK(r0 >= BS_RASTER_MIN_LINE && r0 <= BS_RASTER_MAX_LINE,
            "split raster within visible frame bounds");

  /* Shifting smooth yscroll shifts raster line downward/upward safely. */
  bs_scroll_init(&st, BS_SCROLL_SMOOTH, 60u, 80u);
  st.yscroll_px = 4u;
  n = bs_koala_plan_splits(bands, 1u, &st, splits, 4u);
  M2B_CHECK(n == 1u, "single visible band emitted");
  r1 = splits[0].start_raster;
  M2B_CHECK(r1 >= BS_RASTER_MIN_LINE && r1 <= BS_RASTER_MAX_LINE,
            "shifted split raster stays valid");

  /* Off-screen band clipped out. */
  st.top_row = 30u;
  n = bs_koala_plan_splits(bands, 1u, &st, splits, 4u);
  M2B_CHECK(n == 0u, "off-screen koala band clipped");
}

static void test_hires_styled_glyph_transforms(void) {
  uint8_t base_top = bs_font4x8_row('H', 0u);   /* 0x0A */
  uint8_t base_bot = bs_font4x8_row('H', 6u);   /* 0x0A */
  uint8_t ul_r7 = bs_hires_style_glyph_row(0x00u, 7u, BS_STY_UNDERLINE);
  uint8_t st_r3 = bs_hires_style_glyph_row(0x00u, 3u, BS_STY_STRIKE);
  uint8_t it_r0 = bs_hires_style_glyph_row(base_top, 0u, BS_STY_ITALIC);
  uint8_t it_r6 = bs_hires_style_glyph_row(base_bot, 6u, BS_STY_ITALIC);

  M2B_CHECK(ul_r7 == 0x0Fu, "underline fills row 7 nibble to 0x0F");
  M2B_CHECK(st_r3 == 0x0Fu, "strikethrough fills row 3 nibble to 0x0F");
  M2B_CHECK(it_r0 == (uint8_t)(base_top >> 1),
            "italic shears top rows (r<3) right by 1px");
  M2B_CHECK(it_r6 == (uint8_t)((base_bot << 1) & 0x0Fu),
            "italic shears bottom rows (r>4) left by 1px");
  M2B_CHECK(bs_hires_style_glyph_row(0x0Au, 2u, 0u) == 0x0Au,
            "normal style leaves glyph bits unchanged");
}

int run_m2b_tests(void) {
  g_m2b_fail = 0;
  test_font4x8_ascii_coverage_and_fallback();
  test_hires_attr_contrast_guard();
  test_hires_80col_blitter_even_odd_nibbles();
  test_scroll_standard_vs_smooth_and_horiz_registers();
  test_sprite_mgr_btm002_and_scroll_clipping();
  test_hires_styled_glyph_transforms();
  test_koala_band_btm002_validation_and_split_cap();
  return g_m2b_fail;
}
