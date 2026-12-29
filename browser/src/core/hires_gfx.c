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

#include "breadsurf/hires_gfx.h"

#include "breadsurf/c64_hw.h"

#include <string.h>

/*
 * Clean-room 384-byte packed 4x8 ASCII font covering 0x20..0x7F (96 glyphs).
 * Stored as 48 pairs x 8 scanlines:
 *   even ASCII code -> high nibble (bits 7..4, MSB = leftmost pixel)
 *   odd  ASCII code -> low  nibble (bits 3..0, MSB = leftmost pixel)
 * Rightmost pixel column is kept clear on most glyphs for crisp 80-col spacing.
 */
#define P(a, b) ((uint8_t)(((uint8_t)(a) << 4) | ((uint8_t)(b) & 0x0Fu)))

static const uint8_t kFont4x8Packed[48u * 8u] = {
  /* 0x20 ' ' , 0x21 '!' */
  P(0x0,0x4), P(0x0,0x4), P(0x0,0x4), P(0x0,0x4), P(0x0,0x4), P(0x0,0x0), P(0x0,0x4), P(0x0,0x0),
  /* 0x22 '"' , 0x23 '#' */
  P(0xA,0xA), P(0xA,0xA), P(0x0,0xE), P(0x0,0xA), P(0x0,0xE), P(0x0,0xA), P(0x0,0xA), P(0x0,0x0),
  /* 0x24 '$' , 0x25 '%' */
  P(0x4,0x8), P(0xE,0x2), P(0xA,0x2), P(0xE,0x4), P(0x2,0x4), P(0xE,0x8), P(0x4,0x2), P(0x0,0x0),
  /* 0x26 '&' , 0x27 '\'' */
  P(0x4,0x4), P(0xA,0x4), P(0x4,0x8), P(0xA,0x0), P(0xC,0x0), P(0xA,0x0), P(0x6,0x0), P(0x0,0x0),
  /* 0x28 '(' , 0x29 ')' */
  P(0x2,0x8), P(0x4,0x4), P(0x4,0x4), P(0x4,0x4), P(0x4,0x4), P(0x4,0x4), P(0x2,0x8), P(0x0,0x0),
  /* 0x2A '*' , 0x2B '+' */
  P(0x0,0x0), P(0xA,0x4), P(0x4,0x4), P(0xE,0xE), P(0x4,0x4), P(0xA,0x4), P(0x0,0x0), P(0x0,0x0),
  /* 0x2C ',' , 0x2D '-' */
  P(0x0,0x0), P(0x0,0x0), P(0x0,0x0), P(0x0,0xE), P(0x0,0x0), P(0x4,0x0), P(0x4,0x0), P(0x8,0x0),
  /* 0x2E '.' , 0x2F '/' */
  P(0x0,0x0), P(0x0,0x2), P(0x0,0x2), P(0x0,0x4), P(0x0,0x4), P(0x0,0x8), P(0x4,0x8), P(0x0,0x0),
  /* 0x30 '0' , 0x31 '1' */
  P(0x4,0x4), P(0xA,0xC), P(0xA,0x4), P(0xA,0x4), P(0xA,0x4), P(0xA,0x4), P(0x4,0xE), P(0x0,0x0),
  /* 0x32 '2' , 0x33 '3' */
  P(0x4,0xE), P(0xA,0x2), P(0x2,0x2), P(0x4,0x6), P(0x8,0x2), P(0x8,0x2), P(0xE,0xE), P(0x0,0x0),
  /* 0x34 '4' , 0x35 '5' */
  P(0x2,0xE), P(0x6,0x8), P(0xA,0x8), P(0xE,0xE), P(0x2,0x2), P(0x2,0x2), P(0x2,0xE), P(0x0,0x0),
  /* 0x36 '6' , 0x37 '7' */
  P(0x6,0xE), P(0x8,0x2), P(0x8,0x2), P(0xE,0x4), P(0xA,0x4), P(0xA,0x8), P(0xE,0x8), P(0x0,0x0),
  /* 0x38 '8' , 0x39 '9' */
  P(0xE,0xE), P(0xA,0xA), P(0xA,0xA), P(0xE,0xE), P(0xA,0x2), P(0xA,0x2), P(0xE,0xC), P(0x0,0x0),
  /* 0x3A ':' , 0x3B ';' */
  P(0x0,0x0), P(0x0,0x0), P(0x4,0x4), P(0x0,0x0), P(0x0,0x0), P(0x4,0x4), P(0x0,0x4), P(0x0,0x8),
  /* 0x3C '<' , 0x3D '=' */
  P(0x0,0x0), P(0x2,0x0), P(0x4,0xE), P(0x8,0x0), P(0x4,0xE), P(0x2,0x0), P(0x0,0x0), P(0x0,0x0),
  /* 0x3E '>' , 0x3F '?' */
  P(0x0,0x4), P(0x8,0xA), P(0x4,0x2), P(0x2,0x4), P(0x4,0x4), P(0x8,0x0), P(0x0,0x4), P(0x0,0x0),
  /* 0x40 '@' , 0x41 'A' */
  P(0x6,0x4), P(0x9,0xA), P(0xB,0xA), P(0xB,0xA), P(0x8,0xE), P(0x8,0xA), P(0x6,0xA), P(0x0,0x0),
  /* 0x42 'B' , 0x43 'C' */
  P(0xC,0x6), P(0xA,0x8), P(0xA,0x8), P(0xC,0x8), P(0xA,0x8), P(0xA,0x8), P(0xC,0x6), P(0x0,0x0),
  /* 0x44 'D' , 0x45 'E' */
  P(0xC,0xE), P(0xA,0x8), P(0xA,0x8), P(0xA,0xC), P(0xA,0x8), P(0xA,0x8), P(0xC,0xE), P(0x0,0x0),
  /* 0x46 'F' , 0x47 'G' */
  P(0xE,0x6), P(0x8,0x8), P(0x8,0x8), P(0xC,0xA), P(0x8,0xA), P(0x8,0xA), P(0x8,0x6), P(0x0,0x0),
  /* 0x48 'H' , 0x49 'I' */
  P(0xA,0xE), P(0xA,0x4), P(0xA,0x4), P(0xE,0x4), P(0xA,0x4), P(0xA,0x4), P(0xA,0xE), P(0x0,0x0),
  /* 0x4A 'J' , 0x4B 'K' */
  P(0x6,0xA), P(0x2,0xA), P(0x2,0xC), P(0x2,0x8), P(0xA,0xC), P(0xA,0xA), P(0x4,0xA), P(0x0,0x0),
  /* 0x4C 'L' , 0x4D 'M' */
  P(0x8,0xA), P(0x8,0xE), P(0x8,0xE), P(0x8,0xA), P(0x8,0xA), P(0x8,0xA), P(0xE,0xA), P(0x0,0x0),
  /* 0x4E 'N' , 0x4F 'O' */
  P(0xA,0x4), P(0xE,0xA), P(0xE,0xA), P(0xA,0xA), P(0xA,0xA), P(0xA,0xA), P(0xA,0x4), P(0x0,0x0),
  /* 0x50 'P' , 0x51 'Q' */
  P(0xC,0x4), P(0xA,0xA), P(0xA,0xA), P(0xC,0xA), P(0x8,0xA), P(0x8,0xC), P(0x8,0x6), P(0x0,0x0),
  /* 0x52 'R' , 0x53 'S' */
  P(0xC,0x6), P(0xA,0x8), P(0xA,0x8), P(0xC,0x4), P(0xA,0x2), P(0xA,0x2), P(0xA,0xC), P(0x0,0x0),
  /* 0x54 'T' , 0x55 'U' */
  P(0xE,0xA), P(0x4,0xA), P(0x4,0xA), P(0x4,0xA), P(0x4,0xA), P(0x4,0xA), P(0x4,0xE), P(0x0,0x0),
  /* 0x56 'V' , 0x57 'W' */
  P(0xA,0xA), P(0xA,0xA), P(0xA,0xA), P(0xA,0xA), P(0xA,0xE), P(0x4,0xE), P(0x4,0xA), P(0x0,0x0),
  /* 0x58 'X' , 0x59 'Y' */
  P(0xA,0xA), P(0xA,0xA), P(0x4,0xA), P(0x4,0x4), P(0x4,0x4), P(0xA,0x4), P(0xA,0x4), P(0x0,0x0),
  /* 0x5A 'Z' , 0x5B '[' */
  P(0xE,0xC), P(0x2,0x8), P(0x2,0x8), P(0x4,0x8), P(0x8,0x8), P(0x8,0x8), P(0xE,0xC), P(0x0,0x0),
  /* 0x5C '\' , 0x5D ']' */
  P(0x0,0x6), P(0x8,0x2), P(0x8,0x2), P(0x4,0x2), P(0x4,0x2), P(0x2,0x2), P(0x2,0x6), P(0x0,0x0),
  /* 0x5E '^' , 0x5F '_' */
  P(0x4,0x0), P(0xA,0x0), P(0x0,0x0), P(0x0,0x0), P(0x0,0x0), P(0x0,0x0), P(0x0,0xE), P(0x0,0x0),
  /* 0x60 '`' , 0x61 'a' */
  P(0x8,0x0), P(0x4,0x0), P(0x0,0x6), P(0x0,0xA), P(0x0,0xE), P(0x0,0xA), P(0x0,0xE), P(0x0,0x0),
  /* 0x62 'b' , 0x63 'c' */
  P(0x8,0x0), P(0x8,0x0), P(0xC,0x6), P(0xA,0x8), P(0xA,0x8), P(0xA,0x8), P(0xC,0x6), P(0x0,0x0),
  /* 0x64 'd' , 0x65 'e' */
  P(0x2,0x0), P(0x2,0x0), P(0x6,0x6), P(0xA,0xA), P(0xA,0xE), P(0xA,0x8), P(0x6,0x6), P(0x0,0x0),
  /* 0x66 'f' , 0x67 'g' */
  P(0x2,0x0), P(0x4,0x0), P(0xE,0x6), P(0x4,0xA), P(0x4,0x6), P(0x4,0x2), P(0x4,0x4), P(0x0,0x0),
  /* 0x68 'h' , 0x69 'i' */
  P(0x8,0x4), P(0x8,0x0), P(0xC,0x4), P(0xA,0x4), P(0xA,0x4), P(0xA,0x4), P(0xA,0x4), P(0x0,0x0),
  /* 0x6A 'j' , 0x6B 'k' */
  P(0x2,0x8), P(0x0,0x8), P(0x2,0xA), P(0x2,0xC), P(0x2,0xC), P(0xA,0xA), P(0x4,0xA), P(0x0,0x0),
  /* 0x6C 'l' , 0x6D 'm' */
  P(0xC,0x0), P(0x4,0x0), P(0x4,0xE), P(0x4,0xA), P(0x4,0xE), P(0x4,0xA), P(0x6,0xA), P(0x0,0x0),
  /* 0x6E 'n' , 0x6F 'o' */
  P(0x0,0x0), P(0x0,0x0), P(0xC,0x4), P(0xA,0xA), P(0xA,0xA), P(0xA,0xA), P(0xA,0x4), P(0x0,0x0),
  /* 0x70 'p' , 0x71 'q' */
  P(0x0,0x0), P(0x0,0x0), P(0xC,0x6), P(0xA,0xA), P(0xC,0x6), P(0x8,0x2), P(0x8,0x2), P(0x8,0x2),
  /* 0x72 'r' , 0x73 's' */
  P(0x0,0x0), P(0x0,0x0), P(0x6,0x6), P(0x8,0x8), P(0x8,0x4), P(0x8,0x2), P(0x8,0xC), P(0x0,0x0),
  /* 0x74 't' , 0x75 'u' */
  P(0x4,0x0), P(0x4,0x0), P(0xE,0xA), P(0x4,0xA), P(0x4,0xA), P(0x4,0xA), P(0x2,0x6), P(0x0,0x0),
  /* 0x76 'v' , 0x77 'w' */
  P(0x0,0x0), P(0x0,0x0), P(0xA,0xA), P(0xA,0xA), P(0xA,0xE), P(0xA,0xE), P(0x4,0xA), P(0x0,0x0),
  /* 0x78 'x' , 0x79 'y' */
  P(0x0,0x0), P(0x0,0x0), P(0xA,0xA), P(0xA,0xA), P(0x4,0x6), P(0xA,0x2), P(0xA,0x4), P(0x0,0x0),
  /* 0x7A 'z' , 0x7B '{' */
  P(0x0,0x2), P(0x0,0x4), P(0xE,0x4), P(0x2,0x8), P(0x4,0x4), P(0x8,0x4), P(0xE,0x2), P(0x0,0x0),
  /* 0x7C '|' , 0x7D '}' */
  P(0x4,0x8), P(0x4,0x4), P(0x4,0x4), P(0x4,0x2), P(0x4,0x4), P(0x4,0x4), P(0x4,0x8), P(0x0,0x0),
  /* 0x7E '~' , 0x7F block */
  P(0x0,0xE), P(0x6,0xE), P(0xC,0xE), P(0x0,0xE), P(0x0,0xE), P(0x0,0xE), P(0x0,0xE), P(0x0,0x0)
};

#undef P

uint8_t bs_font4x8_row(uint8_t ascii_ch, uint8_t row) {
  uint8_t idx;
  uint8_t packed;

  if (row >= 8u) {
    return 0u;
  }
  if (ascii_ch < 0x20u) {
    return 0u;
  }
  if (ascii_ch > 0x7Fu) {
    ascii_ch = (uint8_t)'?';
  }
  idx = (uint8_t)(ascii_ch - 0x20u);
  packed = kFont4x8Packed[(uint16_t)(idx >> 1) * 8u + row];
  if ((idx & 1u) == 0u) {
    return (uint8_t)(packed >> 4);
  }
  return (uint8_t)(packed & 0x0Fu);
}

uint8_t bs_hires_attr(uint8_t fg, uint8_t bg) {
  return (uint8_t)(((fg & 0x0Fu) << 4) | (bg & 0x0Fu));
}

#if defined(__clang__) && !defined(BREADSURF_HOST_TEST)
__attribute__((noinline))
#endif
uint8_t bs_hires_safe_attr(uint8_t fg, uint8_t bg) {
  uint8_t f = (uint8_t)(fg & 0x0Fu);
  uint8_t b = (uint8_t)(bg & 0x0Fu);
  if (f == b) {
    f = (b == BS_COLOR_BLACK) ? BS_COLOR_WHITE : BS_COLOR_BLACK;
  }
  return (uint8_t)((f << 4) | b);
}

#if !defined(BREADSURF_80COL) || defined(BREADSURF_HOST_TEST)
void bs_hires_draw_str80_buf(uint8_t *bitmap_8k, uint8_t *screen_1k,
                             uint8_t col80, uint8_t row,
                             const char *ascii_str, uint8_t attr) {
  uint8_t c;
  uint16_t bmp_row_base;
  uint16_t scr_row_base;

  if (bitmap_8k == NULL || screen_1k == NULL || ascii_str == NULL ||
      row >= BS_HIRES_ROWS) {
    return;
  }
  bmp_row_base = (uint16_t)row * 320u;
  scr_row_base = (uint16_t)row * BS_HIRES_CELLS_PER_ROW;

  for (c = col80; *ascii_str != '\0' && c < BS_HIRES_COLS; ++c, ++ascii_str) {
    uint8_t ch = (uint8_t)(*ascii_str);
    uint8_t cell = (uint8_t)(c >> 1);
    uint8_t odd = (uint8_t)(c & 1u);
    uint16_t cell_off = (uint16_t)(bmp_row_base + ((uint16_t)cell << 3));
    uint8_t r;

    for (r = 0u; r < 8u; ++r) {
      uint8_t bits = bs_font4x8_row(ch, r);
      if (odd == 0u) {
        bitmap_8k[cell_off + r] =
            (uint8_t)((bitmap_8k[cell_off + r] & 0x0Fu) | (bits << 4));
      } else {
        bitmap_8k[cell_off + r] =
            (uint8_t)((bitmap_8k[cell_off + r] & 0xF0u) | bits);
      }
    }
    screen_1k[scr_row_base + cell] = attr;
  }
}
#endif

#if defined(BREADSURF_80COL) && !defined(BREADSURF_HOST_TEST)
extern bs_scroll_state_t g_scroll;
#define SC_PTR (&g_scroll)
#else
#define SC_PTR (st)
#endif

void bs_scroll_init(bs_scroll_state_t *st, bs_scroll_mode_t mode,
                    uint16_t total_rows, uint8_t total_cols) {
  (void)st;
  if (SC_PTR == NULL) {
    return;
  }
  memset(SC_PTR, 0, sizeof(*SC_PTR));
  SC_PTR->mode = mode;
  SC_PTR->total_rows = total_rows;
  SC_PTR->total_cols = (total_cols < BS_HIRES_COLS) ? BS_HIRES_COLS : total_cols;
}

uint8_t bs_scroll_viewport_rows(const bs_scroll_state_t *st) {
  uint8_t rows;
  (void)st;
  if (SC_PTR == NULL) {
    return BS_SCROLL_STD_ROWS;
  }
  rows = (SC_PTR->mode == BS_SCROLL_SMOOTH) ? BS_SCROLL_SMOOTH_ROWS
                                            : BS_SCROLL_STD_ROWS;
  if (SC_PTR->horiz_scroll && rows > 1u) {
    --rows;
  }
  return rows;
}

uint8_t bs_scroll_chrome_top_row(const bs_scroll_state_t *st) {
  (void)st;
  if (SC_PTR != NULL && SC_PTR->mode == BS_SCROLL_SMOOTH) {
    return 22u;
  }
  return 0u;
}

int8_t bs_scroll_step_y(bs_scroll_state_t *st, int8_t delta_px) {
  uint8_t vp;
  uint16_t max_top;
  uint16_t old_top;
  uint8_t old_y;
  (void)st;

  if (SC_PTR == NULL || delta_px == 0) {
    return 0;
  }
  vp = bs_scroll_viewport_rows(SC_PTR);
  max_top = (SC_PTR->total_rows > vp) ? (uint16_t)(SC_PTR->total_rows - vp) : 0u;
  old_top = SC_PTR->top_row;
  old_y = SC_PTR->yscroll_px;

  if (SC_PTR->mode != BS_SCROLL_SMOOTH) {
    if (delta_px > 0) {
      if (SC_PTR->top_row < max_top) {
        ++SC_PTR->top_row;
      }
    } else {
      if (SC_PTR->top_row > 0u) {
        --SC_PTR->top_row;
      }
    }
    SC_PTR->yscroll_px = 0u;
    return (SC_PTR->top_row != old_top) ? (int8_t)(delta_px > 0 ? 1 : -1) : 0;
  }

  if (delta_px > 0) {
    int16_t ny = (int16_t)SC_PTR->yscroll_px + (int16_t)delta_px;
    while (ny >= 8) {
      if (SC_PTR->top_row < max_top) {
        ++SC_PTR->top_row;
        ny -= 8;
      } else {
        ny = 7;
        break;
      }
    }
    if (SC_PTR->top_row >= max_top && max_top == 0u) {
      ny = 0;
    }
    SC_PTR->yscroll_px = (uint8_t)ny;
  } else {
    int16_t ny = (int16_t)SC_PTR->yscroll_px + (int16_t)delta_px;
    while (ny < 0) {
      if (SC_PTR->top_row > 0u) {
        --SC_PTR->top_row;
        ny += 8;
      } else {
        ny = 0;
        break;
      }
    }
    SC_PTR->yscroll_px = (uint8_t)ny;
  }

  if (SC_PTR->top_row != old_top || SC_PTR->yscroll_px != old_y) {
    return (delta_px > 0) ? 1 : -1;
  }
  return 0;
}

int8_t bs_scroll_step_x(bs_scroll_state_t *st, int8_t delta_px) {
  uint8_t max_left;
  uint8_t old_left;
  uint8_t old_x;
  (void)st;

  if (SC_PTR == NULL || !SC_PTR->horiz_scroll || delta_px == 0) {
    return 0;
  }
  max_left = (SC_PTR->total_cols > BS_HIRES_COLS)
                 ? (uint8_t)(SC_PTR->total_cols - BS_HIRES_COLS)
                 : 0u;
  old_left = SC_PTR->left_col;
  old_x = SC_PTR->xscroll_px;

  if (delta_px > 0) {
    int16_t nx = (int16_t)SC_PTR->xscroll_px + (int16_t)delta_px;
    while (nx >= 8) {
      if (SC_PTR->left_col < max_left) {
        ++SC_PTR->left_col;
        nx -= 8;
      } else {
        nx = 7;
        break;
      }
    }
    if (max_left == 0u) {
      nx = 0;
    }
    SC_PTR->xscroll_px = (uint8_t)nx;
  } else {
    int16_t nx = (int16_t)SC_PTR->xscroll_px + (int16_t)delta_px;
    while (nx < 0) {
      if (SC_PTR->left_col > 0u) {
        --SC_PTR->left_col;
        nx += 8;
      } else {
        nx = 0;
        break;
      }
    }
    SC_PTR->xscroll_px = (uint8_t)nx;
  }

  if (SC_PTR->left_col != old_left || SC_PTR->xscroll_px != old_x) {
    return (delta_px > 0) ? 1 : -1;
  }
  return 0;
}

uint8_t bs_scroll_vic_d011(const bs_scroll_state_t *st) {
  (void)st;
  if (SC_PTR != NULL && SC_PTR->mode == BS_SCROLL_SMOOTH) {
    /* BMM=1 (0x20) | DEN=1 (0x10) | RSEL=0 (0x00) | YSCROLL (0..7). */
    return (uint8_t)(0x30u | (SC_PTR->yscroll_px & 0x07u));
  }
  /* Standard: BMM=1 | DEN=1 | RSEL=1 | YSCROLL=3 ($3B). */
  return 0x3Bu;
}

uint8_t bs_scroll_vic_d016(const bs_scroll_state_t *st) {
  (void)st;
  if (SC_PTR != NULL && SC_PTR->horiz_scroll) {
    /* CSEL=0 (0x00, 38-col masked edges) | XSCROLL (0..7). */
    return (uint8_t)(SC_PTR->xscroll_px & 0x07u);
  }
  /* Standard/Wrap: CSEL=1 (0x08, full 40-cell width), XSCROLL=0. */
  return 0x08u;
}

uint8_t bs_scroll_thumb_y(const bs_scroll_state_t *st) {
  uint8_t vp;
  uint16_t max_top;
  uint16_t pos;
  uint16_t num;
  uint8_t q = 0u;
  (void)st;

  if (SC_PTR == NULL) {
    return BS_SCROLL_THUMB_MIN_Y;
  }
  vp = bs_scroll_viewport_rows(SC_PTR);
  if (SC_PTR->total_rows <= vp) {
    return BS_SCROLL_THUMB_MIN_Y;
  }
  max_top = (uint16_t)(SC_PTR->total_rows - vp);
  pos = SC_PTR->top_row;
  if (pos >= max_top) {
    return BS_SCROLL_THUMB_MAX_Y;
  }
  while (max_top > 255u) {
    max_top >>= 1;
    pos >>= 1;
  }
  num = (uint16_t)(pos * (uint16_t)(BS_SCROLL_THUMB_MAX_Y - BS_SCROLL_THUMB_MIN_Y));
  while (num >= max_top) {
    num = (uint16_t)(num - max_top);
    ++q;
  }
  return (uint8_t)(BS_SCROLL_THUMB_MIN_Y + q);
}

#if !defined(BREADSURF_80COL) || defined(BREADSURF_HOST_TEST)
void bs_sprite_mgr_init(bs_sprite_mgr_t *mgr) {
  if (mgr == NULL) {
    return;
  }
  memset(mgr, 0, sizeof(*mgr));
}

uint8_t bs_sprite_load_inline(bs_sprite_mgr_t *mgr, uint8_t slot,
                              uint16_t doc_row, uint16_t x_px, uint8_t color,
                              const uint8_t *data, uint16_t len) {
  bs_sprite_slot_t *s;

  if (mgr == NULL || slot >= BS_HIRES_INLINE_SPR_MAX || data == NULL) {
    return 0u;
  }
  if (len != 63u && len != 64u) {
    return 0u;
  }
  s = &mgr->slots[slot];
  s->active = 1u;
  s->doc_row = doc_row;
  s->x_px = (x_px > 320u) ? 320u : x_px;
  s->color = (uint8_t)(color & 0x0Fu);
  memcpy(s->pixels, data, 63u);
  return 1u;
}

void bs_sprite_set_hidden(bs_sprite_mgr_t *mgr, uint8_t hidden) {
  if (mgr != NULL) {
    mgr->hidden = hidden ? 1u : 0u;
  }
}

void bs_sprite_layout_frame(const bs_sprite_mgr_t *mgr,
                            const bs_scroll_state_t *scroll,
                            uint8_t *out_enable_mask,
                            uint16_t out_x[BS_HIRES_INLINE_SPR_MAX],
                            uint8_t out_y[BS_HIRES_INLINE_SPR_MAX]) {
  uint8_t mask = 0u;
  uint8_t i;
  uint8_t vp_rows;
  int16_t vp_start_row;
  int16_t scroll_y_px;
  int16_t min_y;
  int16_t max_y;

  if (out_enable_mask == NULL || out_x == NULL || out_y == NULL) {
    return;
  }
  memset(out_x, 0, sizeof(uint16_t) * BS_HIRES_INLINE_SPR_MAX);
  memset(out_y, 0, BS_HIRES_INLINE_SPR_MAX);

  if (mgr == NULL || scroll == NULL || mgr->hidden) {
    *out_enable_mask = 0u;
    return;
  }

  vp_rows = bs_scroll_viewport_rows(scroll);
  vp_start_row = (scroll->mode == BS_SCROLL_SMOOTH) ? 0 : 2;
  scroll_y_px = (int16_t)(((int16_t)scroll->top_row << 3) +
                          (int16_t)scroll->yscroll_px);
  min_y = (int16_t)(50 + (vp_start_row << 3));
  max_y = (int16_t)(min_y + ((int16_t)vp_rows << 3) - 1);

  for (i = 0u; i < BS_HIRES_INLINE_SPR_MAX; ++i) {
    const bs_sprite_slot_t *s = &mgr->slots[i];
    int16_t sy;
    if (!s->active) {
      continue;
    }
    sy = (int16_t)(min_y + ((int16_t)s->doc_row << 3) - scroll_y_px);
    if (sy < min_y || sy > max_y) {
      continue;
    }
    mask |= (uint8_t)(1u << i);
    out_x[i] = (uint16_t)(24u + s->x_px);
    out_y[i] = (uint8_t)sy;
  }
  *out_enable_mask = mask;
}

uint8_t bs_koala_validate_image(const uint8_t *data, uint16_t len) {
  if (data == NULL || len != BS_KOALA_BYTES) {
    return 0u;
  }
  return 1u;
}

uint8_t bs_koala_plan_splits(const bs_koala_band_t *bands, uint8_t count,
                             const bs_scroll_state_t *scroll,
                             bs_koala_split_t *out_splits,
                             uint8_t max_splits) {
  uint8_t out_n = 0u;
  uint8_t cap;
  uint8_t i;
  uint8_t vp_start_row;
  uint8_t vp_rows;
  int16_t scroll_y_px;
  int16_t vp_top_raster;
  int16_t vp_bot_raster;

  if (bands == NULL || scroll == NULL || out_splits == NULL ||
      max_splits == 0u) {
    return 0u;
  }
  cap = (max_splits > BS_KOALA_MAX_SPLITS) ? BS_KOALA_MAX_SPLITS : max_splits;
  vp_start_row = (scroll->mode == BS_SCROLL_SMOOTH) ? 0u : 2u;
  vp_rows = bs_scroll_viewport_rows(scroll);
  scroll_y_px = (int16_t)(((int16_t)scroll->top_row << 3) +
                          (int16_t)scroll->yscroll_px);
  vp_top_raster = (int16_t)(BS_RASTER_MIN_LINE + ((int16_t)vp_start_row << 3));
  vp_bot_raster = (int16_t)(vp_top_raster + ((int16_t)vp_rows << 3) - 1);
  if (vp_bot_raster > (int16_t)BS_RASTER_MAX_LINE) {
    vp_bot_raster = (int16_t)BS_RASTER_MAX_LINE;
  }

  for (i = 0u; i < count && out_n < cap; ++i) {
    int16_t r_start = (int16_t)(vp_top_raster +
                                ((int16_t)bands[i].doc_row << 3) - scroll_y_px);
    int16_t r_end = (int16_t)(r_start + ((int16_t)bands[i].height_rows << 3) - 1);

    if (r_end < vp_top_raster || r_start > vp_bot_raster) {
      continue;
    }
    if (r_start < (int16_t)BS_RASTER_MIN_LINE) {
      r_start = (int16_t)BS_RASTER_MIN_LINE;
    }
    if (r_end > (int16_t)BS_RASTER_MAX_LINE) {
      r_end = (int16_t)BS_RASTER_MAX_LINE;
    }
    out_splits[out_n].start_raster = (uint8_t)r_start;
    out_splits[out_n].end_raster = (uint8_t)r_end;
    out_splits[out_n].bg_color = (uint8_t)(bands[i].bg_color & 0x0Fu);
    out_splits[out_n].band_index = i;
    ++out_n;
  }

  return out_n;
}
#endif
