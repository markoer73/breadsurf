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

#include "breadsurf/mouse.h"

#include "breadsurf/bbs_phonebook.h"

#include <string.h>

int8_t bs_mouse_pot_delta(uint8_t cur_pot, uint8_t prev_pot) {
  uint8_t diff = (uint8_t)((cur_pot - prev_pot) & 0x7Fu);
  if (diff >= 64u) {
    return (int8_t)((int16_t)diff - 128);
  }
  return (int8_t)diff;
}

void bs_mouse_state_init(bs_mouse_state_t *st) {
  memset(st, 0, sizeof(*st));
  st->x = 160u;
  st->y = 100u;
}

#ifdef BREADSURF_HOST_TEST
void bs_mouse_set_cursor_mode(bs_mouse_state_t *st, bs_cursor_mode_t mode) {
  uint8_t m = ((uint8_t)mode <= (uint8_t)BS_CURSOR_BUSY)
                  ? (uint8_t)mode
                  : (uint8_t)BS_CURSOR_ARROW;
  if (st->cursor_mode != m) {
    st->cursor_mode = m;
    st->anim_frame = 0u;
    st->anim_tick = 0u;
  }
}

uint8_t bs_mouse_anim_tick(bs_mouse_state_t *st) {
  if (st->cursor_mode == BS_CURSOR_ARROW) {
    return 0u;
  }
  if (++st->anim_tick >= 10u) {
    st->anim_tick = 0u;
    st->anim_frame = (uint8_t)((st->anim_frame + 1u) & 7u);
    return 1u;
  }
  return 0u;
}
#endif

#ifdef __mos__
__attribute__((noinline))
#endif
static uint16_t clamp_coord(int16_t v, uint16_t hi) {
  if (v < 0) {
    return 0u;
  }
  if ((uint16_t)v > hi) {
    return hi;
  }
  return (uint16_t)v;
}

#ifdef BREADSURF_HOST_TEST
static void add_clamped_i8(bs_mouse_state_t *st, int8_t dx, int8_t dy) {
  st->x = clamp_coord((int16_t)st->x + (int16_t)dx, BS_MOUSE_MAX_X);
  st->y = clamp_coord((int16_t)st->y + (int16_t)dy, BS_MOUSE_MAX_Y);
}
#else
extern bs_mouse_state_t g_mouse;
#ifdef __mos__
__attribute__((noinline))
#endif
static void add_clamped_g(int8_t dx, int8_t dy) {
  g_mouse.x = clamp_coord((int16_t)g_mouse.x + (int16_t)dx, BS_MOUSE_MAX_X);
  g_mouse.y = clamp_coord((int16_t)g_mouse.y + (int16_t)dy, BS_MOUSE_MAX_Y);
}
#endif

#ifdef BREADSURF_HOST_TEST
void bs_mouse_apply_sample(bs_mouse_state_t *st,
                           uint8_t pot_x,
                           uint8_t pot_y,
                           uint8_t left_pressed,
                           uint8_t right_pressed) {
  if ((st->pot_inited & 1u) == 0u) {
    st->prev_pot_x = pot_x;
    st->prev_pot_y = pot_y;
    st->pot_inited |= 1u;
  } else {
    int8_t dx = bs_mouse_pot_delta(pot_x, st->prev_pot_x);
    int8_t dy = bs_mouse_pot_delta(pot_y, st->prev_pot_y);
    st->prev_pot_x = pot_x;
    st->prev_pot_y = pot_y;
    /* Standard Commodore 1351: POTY increases upward (inverted vs screen Y). */
    add_clamped_i8(st, dx, (int8_t)(-dy));
  }

  st->left_clicked = (left_pressed && !st->left_down) ? 1u : 0u;
  st->left_down = left_pressed ? 1u : 0u;
  st->right_clicked = (right_pressed && !st->right_down) ? 1u : 0u;
  st->right_down = right_pressed ? 1u : 0u;
}

uint8_t bs_mouse_apply_hid_mailbox(bs_mouse_state_t *st,
                                   uint8_t hid_status,
                                   int8_t dx,
                                   int8_t dy,
                                   uint8_t *left_out,
                                   uint8_t *right_out) {
  if ((hid_status & 0x80u) == 0u) {
    return 0u;
  }
  add_clamped_i8(st, dx, dy);
  if ((hid_status & 0x0Fu) != 0x0Fu) {
    int8_t jx = 0;
    int8_t jy = 0;
    if ((hid_status & 0x01u) == 0u) jy = -2;
    if ((hid_status & 0x02u) == 0u) jy += 2;
    if ((hid_status & 0x04u) == 0u) jx = -2;
    if ((hid_status & 0x08u) == 0u) jx += 2;
    add_clamped_i8(st, jx, jy);
  }
  if (left_out != NULL && (hid_status & 0x50u) != 0x50u) {
    *left_out = 1u;
  }
  if (right_out != NULL && (hid_status & 0x20u) == 0u) {
    *right_out = 1u;
  }
  return 1u;
}
#endif

void bs_mouse_hit_test(const bs_tab_manager_t *mgr,
                       uint16_t x,
                       uint16_t y,
                       bs_hit_result_t *out) {
  const bs_tab_t *active = NULL;
  uint8_t col;
  uint8_t row;
  uint8_t i;
  uint8_t tab_x = 0u;
#if defined(BREADSURF_HOST_TEST) || defined(BREADSURF_80COL)
  uint8_t tab_row;
  uint8_t addr_row;
#endif
#if defined(BREADSURF_HOST_TEST)
  uint8_t is80;
#endif

  out->kind = BS_HIT_NONE;
  out->index = 0u;

  col = (uint8_t)(x >> 3);
  row = (uint8_t)(y >> 3);
#if defined(BREADSURF_HOST_TEST)
  is80 = (mgr->display_cols >= 80u) ? 1u : 0u;
#endif
#if defined(BREADSURF_HOST_TEST) || defined(BREADSURF_80COL)
  tab_row = (mgr->scroll_mode == BS_SCROLL_SMOOTH) ? 22u : 0u;
  addr_row = (uint8_t)(tab_row + 1u);
#endif

  /* Tab Bar: Row 0 in Standard mode, Row 22 in Smooth Scroll mode. */
#if defined(BREADSURF_HOST_TEST) || defined(BREADSURF_80COL)
  if (row == tab_row) {
#else
  if (row == 0u) {
#endif
#if defined(BREADSURF_VDC)
    {
      uint8_t col80 = (uint8_t)(x >> 2);
      if (col80 >= 74u) {
        out->kind = BS_HIT_NEW_TAB;
        return;
      }
      {
        const bs_tab_t *t = mgr->tabs;
        uint8_t tx80 = 0u;
        for (i = 0u; i < BS_MAX_TABS_HARD && tx80 < 72u; ++i, ++t) {
          if (t->in_use) {
            if (col80 >= tx80 && col80 < (uint8_t)(tx80 + 14u)) {
              out->kind = BS_HIT_TAB;
              out->index = i;
              return;
            }
            tx80 = (uint8_t)(tx80 + 15u);
          }
        }
      }
      return;
    }
#endif
#if defined(BREADSURF_HOST_TEST)
    uint8_t stride = is80 ? 8u : 9u;
    uint8_t plus_col = is80 ? 35u : 36u;
#elif defined(BREADSURF_80COL)
    const uint8_t stride = 8u;
    const uint8_t plus_col = 35u;
#else
    const uint8_t stride = 9u;
    const uint8_t plus_col = 36u;
#endif
    if (col >= plus_col) {
      out->kind = BS_HIT_NEW_TAB;
      return;
    }
    {
      const bs_tab_t *t = mgr->tabs;
      for (i = 0u; i < BS_MAX_TABS_HARD && tab_x < 34u; ++i, ++t) {
        if (t->in_use) {
          if (col >= tab_x && col < (uint8_t)(tab_x + 8u)) {
            out->kind = BS_HIT_TAB;
            out->index = i;
            return;
          }
          tab_x = (uint8_t)(tab_x + stride);
        }
      }
    }
    return;
  }

  /* Address Bar: Row 1 in Standard mode, Row 23 in Smooth Scroll mode. */
#if defined(BREADSURF_HOST_TEST) || defined(BREADSURF_80COL)
  if (row == addr_row) {
#else
  if (row == 1u) {
#endif
#if defined(BREADSURF_VDC)
    if (mgr->loading && (uint8_t)(x >> 2) <= 6u) {
      out->kind = BS_HIT_STOP;
      return;
    }
#else
    if (mgr->loading && col >= 34u) {
      out->kind = BS_HIT_STOP;
      return;
    }
#endif
    out->kind = BS_HIT_ADDR_BAR;
    return;
  }

  /* Row 24: Status Bar (SID:ON/OFF).
   * 40-col: cols 31..39; 80-col: col80 34..45 (cell40 17..22). */
  if (row == 24u) {
#if defined(BREADSURF_HOST_TEST)
    if (is80 ? (col >= 17u && col <= 22u) : (col >= 31u)) {
#elif defined(BREADSURF_80COL)
    if (col >= 17u && col <= 22u) {
#else
    if (col >= 31u) {
#endif
      out->kind = BS_HIT_SID_TOGGLE;
      return;
    }
  }

  if (mgr->active_index < BS_MAX_TABS_HARD) {
    const bs_tab_t *act = bs_tabs_at(mgr, mgr->active_index);
    if (act->in_use) {
      active = act;
    }
  }
  if (active == NULL) {
    return;
  }

#ifndef BREADSURF_NO_TELNET
  /* BBS Phonebook clickable rows (rows 6 .. 6 + count - 1) on about:bbs. */
  if (active->kind == BS_TAB_BBS && strcmp(active->url, "about:bbs") == 0) {
    uint8_t cnt = bs_bbs_count();
    if (cnt > 14u) {
      cnt = 14u;
    }
    if (row >= 6u && row < (uint8_t)(6u + cnt) && col >= 1u && col <= 38u) {
      out->kind = BS_HIT_BBS_ENTRY;
      out->index = (uint8_t)(row - 6u);
      return;
    }
    return;
  }
#endif

  /* Welcome / Speed Dial clickable shortcuts on Web tab. */
  if (active->kind == BS_TAB_WEB) {
#if defined(BREADSURF_HOST_TEST) || defined(BREADSURF_80COL)
#if defined(BREADSURF_HOST_TEST)
    if (is80)
#endif
    {
      /* Text at col80=2: "[1-4]Tab [+]New [X]Cls [B]BBS [C]Cache" */
      static const uint8_t kSc80Hi[4] = {8u, 11u, 15u, 20u};
      static const uint8_t kSc80Id[4] = {
          BS_SHORTCUT_NEW_TAB, BS_SHORTCUT_CLOSE_TAB,
          BS_SHORTCUT_OPEN_BBS, BS_SHORTCUT_OPEN_CACHE};
      uint8_t wrow = (mgr->scroll_mode == BS_SCROLL_SMOOTH) ? 5u : 7u;
      if (row == wrow && col >= 5u) {
        for (i = 0u; i < 4u; ++i) {
          if (col <= kSc80Hi[i]) {
            out->kind = BS_HIT_SHORTCUT;
            out->index = kSc80Id[i];
            break;
          }
        }
      }
      return;
    }
#endif
#if defined(BREADSURF_HOST_TEST) || !defined(BREADSURF_80COL)
    {
      static const uint8_t kScRow[7] = {8u, 10u, 10u, 12u, 12u, 14u, 14u};
      static const uint8_t kScColLo[7] = {21u, 3u, 21u, 3u, 21u, 3u, 21u};
      static const uint8_t kScColHi[7] = {38u, 20u, 38u, 20u, 38u, 20u, 38u};
      for (i = 0u; i < 7u; ++i) {
        if (row == kScRow[i] && col >= kScColLo[i] && col <= kScColHi[i]) {
          out->kind = BS_HIT_SHORTCUT;
          out->index = i;
          return;
        }
      }
    }
#endif
  }
}

#ifdef BREADSURF_HOST_TEST
/* SoA byte tables eliminate 2D [N][2] stride arithmetic on 6502. */
/* Classic crisp 12x15 diagonal pointer arrow (tip hotspot at top-left 0,0). */
static const uint8_t kArrowB0[15] = {
  0x80u, 0xC0u, 0xE0u, 0xF0u, 0xF8u, 0xFCu, 0xFEu, 0xFFu,
  0xFFu, 0xF8u, 0xDCu, 0x8Cu, 0x06u, 0x06u, 0x03u
};

/* Upright 13x13 hourglass half-outline (rows 0..6, mirrored for 7..12). */
static const uint8_t kHgHalfB0[7] = {
  0xFFu, 0x40u, 0x40u, 0x20u, 0x10u, 0x08u, 0x05u
};
static const uint8_t kHgHalfB1[7] = {
  0xF8u, 0x10u, 0x10u, 0x20u, 0x40u, 0x80u, 0x00u
};

/* Centered symmetric sand width masks for upright rows (widths 0,1,3,5,7). */
static const uint8_t kSandMaskB0[5] = {0x00u, 0x02u, 0x07u, 0x0Fu, 0x1Fu};
static const uint8_t kSandMaskB1[5] = {0x00u, 0x00u, 0x00u, 0x80u, 0xC0u};

/* 5 draining frames x 5 packed row-pairs (rows 2..11, hi=even, lo=odd). */
static const uint8_t kSandLvl[25] = {
  0x43u, 0x21u, 0x10u, 0x00u, 0x00u,
  0x03u, 0x21u, 0x11u, 0x00u, 0x12u,
  0x00u, 0x21u, 0x10u, 0x10u, 0x23u,
  0x00u, 0x01u, 0x11u, 0x02u, 0x34u,
  0x00u, 0x00u, 0x00u, 0x12u, 0x34u
};

/* Frame 5: 45-deg CW tilt (frame 7 reuses vertical mirror [13 - r]). */
static const uint8_t kHgTilt45B0[14] = {
  0x01u, 0x03u, 0x04u, 0x08u, 0x08u, 0x04u, 0x06u,
  0x23u, 0xDDu, 0x6Eu, 0x36u, 0x1Du, 0x0Eu, 0x04u
};
static const uint8_t kHgTilt45B1[14] = {
  0x00u, 0x80u, 0xC0u, 0x60u, 0x30u, 0x18u, 0x20u,
  0x00u, 0x00u, 0x80u, 0x80u, 0x00u, 0x00u, 0x00u
};

/* Frame 6: 90-deg horizontal hourglass half (rows 1..6, mirrored for 7..12). */
static const uint8_t kHgHorizB0[6] = {
  0x80u, 0xE0u, 0xB0u, 0xB8u, 0xB7u, 0xB0u
};
static const uint8_t kHgHorizB1[6] = {
  0x08u, 0x38u, 0x48u, 0x88u, 0x08u, 0x08u
};

void bs_mouse_render_cursor_bitmap(uint8_t mode, uint8_t frame,
                                   uint8_t out_sprite63[63]) {
  uint8_t r;
  uint8_t *dst = out_sprite63;
  memset(out_sprite63, 0, 63u);
  if (mode == BS_CURSOR_BUSY) {
    uint8_t f = (uint8_t)(frame & 7u);
    const uint8_t *sl = kSandLvl + (uint8_t)((f << 2) + f);
    for (r = 0u; r < 14u; ++r, dst += 3u) {
      uint8_t b0 = 0u;
      uint8_t b1 = 0u;
      if (f < 5u) {
        if (r < 13u) {
          uint8_t mr = (r < 7u) ? r : (uint8_t)(12u - r);
          b0 = kHgHalfB0[mr];
          b1 = kHgHalfB1[mr];
          if (r >= 2u && r <= 11u) {
            uint8_t sr = (uint8_t)(r - 2u);
            uint8_t pk = sl[sr >> 1];
            uint8_t lv = (sr & 1u) ? (uint8_t)(pk & 0x0Fu) : (uint8_t)(pk >> 4);
            b0 |= kSandMaskB0[lv];
            b1 |= kSandMaskB1[lv];
          }
        }
      } else if (f == 6u) {
        if (r >= 1u && r <= 12u) {
          uint8_t mr = (r <= 6u) ? (uint8_t)(r - 1u) : (uint8_t)(12u - r);
          b0 = kHgHorizB0[mr];
          b1 = kHgHorizB1[mr];
        }
      } else {
        uint8_t mr = (f == 5u) ? r : (uint8_t)(13u - r);
        b0 = kHgTilt45B0[mr];
        b1 = kHgTilt45B1[mr];
      }
      dst[0] = b0;
      dst[1] = b1;
    }
  } else {
    static const uint8_t kMiniHg[7][9] = {
        {0x7Fu, 0x7Fu, 0x3Eu, 0x1Cu, 0x08u, 0x14u, 0x22u, 0x41u, 0x7Fu},
        {0x7Fu, 0x5Du, 0x3Eu, 0x1Cu, 0x08u, 0x1Cu, 0x22u, 0x49u, 0x7Fu},
        {0x7Fu, 0x41u, 0x3Eu, 0x1Cu, 0x08u, 0x1Cu, 0x2Au, 0x5Du, 0x7Fu},
        {0x7Fu, 0x41u, 0x22u, 0x1Cu, 0x08u, 0x1Cu, 0x3Eu, 0x5Du, 0x7Fu},
        {0x7Fu, 0x41u, 0x22u, 0x14u, 0x08u, 0x1Cu, 0x3Eu, 0x7Fu, 0x7Fu},
        {0x0Cu, 0x12u, 0x22u, 0x44u, 0x38u, 0x22u, 0x44u, 0x48u, 0x30u},
        {0x00u, 0x41u, 0x63u, 0x55u, 0x49u, 0x55u, 0x63u, 0x41u, 0x00u}
    };
    for (r = 0u; r < 15u; ++r, dst += 3u) {
      dst[0] = kArrowB0[r];
    }
    out_sprite63[25] = 0x80u;
    if (mode == BS_CURSOR_LOADING) {
      uint8_t f = (uint8_t)(frame & 7u);
      for (r = 0u; r < 9u; ++r) {
        uint8_t b2 = (f == 7u) ? kMiniHg[5][8u - r] : kMiniHg[f][r];
        out_sprite63[(10u + r) * 3u + 2u] = b2;
      }
    }
  }
}
#endif /* BREADSURF_HOST_TEST */

#ifndef BREADSURF_HOST_TEST

#include "breadsurf/c64_hw.h"
#ifdef BREADSURF_VDC
#include "breadsurf/c128_vdc.h"
#include "breadsurf/c64_ui.h"
#include "breadsurf/c64_vdc.h"
#endif

#include <6502.h>

#ifdef BREADSURF_80COL
/* VIC-II Bank 3 Sprite 0 at $CC00 (64-byte aligned, ptr = 48 at $CBF8). */
#define BS_SPRITE0_ADDR ((uint8_t *)0xCC00u)
#define BS_SPRITE0_PTR  ((volatile uint8_t *)0xCBF8u)
#define BS_SPRITE0_VAL  48u
#else
/* Bank 0 unused Datasette buffer $0340..$037F (64-byte aligned, ptr = 13). */
#define BS_SPRITE0_ADDR ((uint8_t *)0x0340u)
#define BS_SPRITE0_PTR  ((volatile uint8_t *)0x07F8u)
#define BS_SPRITE0_VAL  13u
#endif

#ifndef BREADSURF_VDC
static void upload_sprite0_shape(void) {
  bs_asm_render_cursor(BS_SPRITE0_ADDR, g_mouse.cursor_mode, g_mouse.anim_frame);
  *(volatile uint8_t *)0xD027u = (g_mouse.cursor_mode == BS_CURSOR_BUSY) ? 7u : 1u;
}

static void update_vic_sprite0_pos(void) {
  uint16_t vx = g_mouse.x + 24u;
  uint8_t vy = (uint8_t)(g_mouse.y + 50u);

  *(volatile uint8_t *)0xD000u = (uint8_t)(vx & 0xFFu);
  *(volatile uint8_t *)0xD001u = vy;
  if (vx >= 256u) {
    *(volatile uint8_t *)0xD010u = (uint8_t)(*(volatile uint8_t *)0xD010u | 0x01u);
  } else {
    *(volatile uint8_t *)0xD010u = (uint8_t)(*(volatile uint8_t *)0xD010u & 0xFEu);
  }
}
#else
static uint16_t g_vdc_last_cursor_cell = 0xFFFFu;

static void update_vdc_cursor_style(void) {
  bs_vdc_write_reg(10u, bs_vdc_cursor_r10(g_mouse.cursor_mode));
  bs_vdc_write_reg(11u, 0x07u);
}

static void update_vdc_cursor_pos(uint8_t force) {
  uint16_t cell = bs_vdc_cursor_cell(g_mouse.x, g_mouse.y, bs_ui_vdc_rows());
  if (!force && cell == g_vdc_last_cursor_cell) {
    return;
  }
  g_vdc_last_cursor_cell = cell;
  bs_vdc_write_reg(14u, (uint8_t)(cell >> 8));
  bs_vdc_write_reg(15u, (uint8_t)(cell & 0xFFu));
}

void bs_mouse_hw_sync_vdc(void) {
  if (g_mouse.visible) {
    update_vdc_cursor_style();
    update_vdc_cursor_pos(1u);
  }
}
#endif

void bs_mouse_hw_init_g(void) {
  memset(&g_mouse, 0, sizeof(g_mouse));
  g_mouse.x = 160u;
  g_mouse.y = 100u;
#ifndef BREADSURF_VDC
  upload_sprite0_shape();

  *BS_SPRITE0_PTR = BS_SPRITE0_VAL;
  /* Crisp high-res foreground sprite 0 (no double-size, no multicolor). */
  *(volatile uint8_t *)0xD017u = (uint8_t)(*(volatile uint8_t *)0xD017u & 0xFEu);
  *(volatile uint8_t *)0xD01Du = (uint8_t)(*(volatile uint8_t *)0xD01Du & 0xFEu);
  *(volatile uint8_t *)0xD01Cu = (uint8_t)(*(volatile uint8_t *)0xD01Cu & 0xFEu);
  *(volatile uint8_t *)0xD01Bu = (uint8_t)(*(volatile uint8_t *)0xD01Bu & 0xFEu);

  update_vic_sprite0_pos();
  *(volatile uint8_t *)0xD015u = (uint8_t)(*(volatile uint8_t *)0xD015u | 0x01u);
  g_mouse.visible = 1u;
#else
  g_mouse.visible = 1u;
  g_vdc_last_cursor_cell = 0xFFFFu;
  update_vdc_cursor_style();
  update_vdc_cursor_pos(1u);
#endif

  /* Probe clear-on-read $DE29/$DE2A so unmapped VIC open-bus ($FF) never
   * triggers false USB/BT HID cursor drift on cartridges without a mailbox. */
  (void)*(volatile uint8_t *)0xDE29u;
  (void)*(volatile uint8_t *)0xDE2Au;
  if ((*(volatile uint8_t *)0xDE29u | *(volatile uint8_t *)0xDE2Au) == 0u) {
    g_mouse.pot_inited |= 2u;
  }
}

void bs_mouse_hw_set_busy_g(uint8_t busy) {
  uint8_t m = (busy <= (uint8_t)BS_CURSOR_BUSY) ? busy : (uint8_t)BS_CURSOR_BUSY;
  if (g_mouse.cursor_mode != m) {
    g_mouse.cursor_mode = m;
    g_mouse.anim_frame = 0u;
    g_mouse.anim_tick = (m != BS_CURSOR_ARROW) ? *(volatile uint8_t *)0x00A2u : 0u;
#ifndef BREADSURF_VDC
    if (g_mouse.visible) {
      upload_sprite0_shape();
    }
#else
    if (g_mouse.visible) {
      update_vdc_cursor_style();
    }
#endif
  }
}

#ifdef __mos__
__attribute__((noinline))
#endif
void bs_mouse_hw_service(void) {
  uint8_t saved_pra;
  uint8_t pot_x;
  uint8_t pot_y;
  uint8_t port1_bits;
  uint8_t left_pressed;
  uint8_t right_pressed;

  /* Sample SID POTX/POTY and CIA1 Port 1 buttons atomically vs KERNAL IRQ. */
#ifdef __CC65__
  SEI();
#else
  __asm__ volatile("sei");
#endif
  saved_pra = *(volatile uint8_t *)0xDC00u;
  /* Select Control Port 1 on CIA1 PRA bits 6..7 (PA6=1, PA7=0) for 1351 mux. */
  *(volatile uint8_t *)0xDC00u = (uint8_t)((saved_pra & 0x3Fu) | 0x40u);
  pot_x = *(volatile uint8_t *)0xD419u;
  pot_y = *(volatile uint8_t *)0xD41Au;

  /* Deselect keyboard rows ($FF) while reading Control Port 1 on $DC01. */
  *(volatile uint8_t *)0xDC00u = 0xFFu;
  port1_bits = *(volatile uint8_t *)0xDC01u;
  *(volatile uint8_t *)0xDC00u = saved_pra;
#ifdef __CC65__
  CLI();
#else
  __asm__ volatile("cli");
#endif

  /* Port 1 active-low buttons: bit 4 = left (fire), bit 0 = right (up). */
  left_pressed = ((port1_bits & 0x10u) == 0u) ? 1u : 0u;
  right_pressed = ((port1_bits & 0x01u) == 0u) ? 1u : 0u;

  /* Prevent Port 1 button lines on $DC01 from injecting ghost KERNAL keypresses
   * (including on the release edge after an IRQ scanned PB4 while held). */
  if (left_pressed || right_pressed || g_mouse.left_down || g_mouse.right_down) {
    *(volatile uint8_t *)0xC6u = 0u;
  }

  /* Zero-cable USB 2.0 + Bluetooth 5.0 HID mailbox ($DE28-$DE2A) when active
   * (bit 7 set): merges deltas & buttons alongside 1351/CIA1 even when SCPU OFF. */
  if ((g_mouse.pot_inited & 1u) == 0u) {
    g_mouse.pot_inited |= 1u;
  } else {
    add_clamped_g(bs_mouse_pot_delta(pot_x, g_mouse.prev_pot_x),
                  (int8_t)(-bs_mouse_pot_delta(pot_y, g_mouse.prev_pot_y)));
  }
  g_mouse.prev_pot_x = pot_x;
  g_mouse.prev_pot_y = pot_y;
  if ((g_mouse.pot_inited & 2u) != 0u) {
    uint8_t hid_st = *(volatile uint8_t *)0xDE28u;
    if ((hid_st & 0x80u) != 0u) {
      uint8_t j2 = *(volatile uint8_t *)0xDE2Bu;
      int8_t jx = 0;
      int8_t jy = 0;
      if ((j2 & 0x80u) != 0u) hid_st &= j2;
      add_clamped_g((int8_t)*(volatile uint8_t *)0xDE29u,
                    (int8_t)*(volatile uint8_t *)0xDE2Au);
      if ((hid_st & 0x01u) == 0u) jy = -2;
      if ((hid_st & 0x02u) == 0u) jy += 2;
      if ((hid_st & 0x04u) == 0u) jx = -2;
      if ((hid_st & 0x08u) == 0u) jx += 2;
      add_clamped_g(jx, jy);
      if ((hid_st & 0x50u) != 0x50u) left_pressed = 1u;
      if ((hid_st & 0x20u) == 0u) right_pressed = 1u;
    }
  }
  if (left_pressed && !g_mouse.left_down) {
    g_mouse.left_clicked = 1u;
  }
  g_mouse.left_down = left_pressed;
  if (right_pressed && !g_mouse.right_down) {
    g_mouse.right_clicked = 1u;
  }
  g_mouse.right_down = right_pressed;
#ifndef BREADSURF_VDC
  if (g_mouse.visible) {
    if (g_mouse.cursor_mode != BS_CURSOR_ARROW) {
      uint8_t now_j = *(volatile uint8_t *)0x00A2u;
      if ((uint8_t)(now_j - g_mouse.anim_tick) >= 6u) {
        g_mouse.anim_tick = now_j;
        g_mouse.anim_frame = (uint8_t)((g_mouse.anim_frame + 1u) & 7u);
        upload_sprite0_shape();
      }
    }
    update_vic_sprite0_pos();
  }
#else
  if (g_mouse.visible) {
    update_vdc_cursor_pos(0u);
  }
#endif
}

void bs_mouse_hw_shutdown_g(void) {
#ifndef BREADSURF_VDC
  *(volatile uint8_t *)0xD015u = (uint8_t)(*(volatile uint8_t *)0xD015u & 0xFEu);
#else
  bs_vdc_write_reg(10u, 0x20u);
  g_vdc_last_cursor_cell = 0xFFFFu;
#endif
  g_mouse.visible = 0u;
}

#endif /* !BREADSURF_HOST_TEST */
