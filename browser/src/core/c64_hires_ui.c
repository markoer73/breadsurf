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
 * @file c64_hires_ui.c
 * @brief Compact VIC-II Bank 3 Hi-Res Bitmap (320x200, 80-col 4x8 font) UI,
 *        hardware-direct Sprites 0-7 coordination, and Dual Scroll engine.
 */

#include "breadsurf/c64_ui.h"

#include "breadsurf/bbs_phonebook.h"
#include "breadsurf/bs_clip.h"
#include "breadsurf/cookies.h"
#include "breadsurf/c64_hw.h"
#include "breadsurf/extmem.h"
#include "breadsurf/hires_gfx.h"
#include "breadsurf/net_ip.h"
#include "breadsurf/page_cache.h"
#include "breadsurf/sid_sfx.h"
#include "breadsurf/style_palette.h"
#include "breadsurf/url.h"

#include <stddef.h>
#include <string.h>

extern uint8_t bs_hires_cell_buf[8];
extern uint8_t bs_hires_glyph_rows[8];
void bs_asm_hires_clear(uint8_t attr);
void bs_asm_hires_fill_row(uint8_t row, uint8_t attr, uint8_t fill_byte);
void bs_asm_hires_blit_pair(uint8_t cell40, uint8_t row, uint8_t attr);
void bs_asm_hires_blit80(uint8_t col80, uint8_t row, uint8_t attr);

#define CTX_ITEMS 10u

#if defined(__clang__) && !defined(BREADSURF_HOST_TEST)
#define BS_UI80_NOINLINE __attribute__((noinline))
#else
#define BS_UI80_NOINLINE
#endif

#if defined(BREADSURF_80COL) && !defined(BREADSURF_HOST_TEST)
extern char g_line[BS_TAB_URL_MAX + 1u];
#else
static char g_line[BS_TAB_URL_MAX + 1u];
#endif
extern bs_url_t g_shared_url;
#define g_addr_parsed g_shared_url

bs_scroll_state_t g_scroll;
static uint8_t g_spr_hidden;

static uint8_t g_ui_net_mode = 0u;
static uint8_t g_ui_has_rtc = 0u;
static uint32_t g_ui_t1_sec = 0u;

/* Sprite 1: slim 4px-wide scrollbar thumb / HTTPS padlock indicator. */
static const uint8_t kThumbSprite[30] = {
  0xF0u, 0x00u, 0x00u,
  0x90u, 0x00u, 0x00u,
  0x90u, 0x00u, 0x00u,
  0x90u, 0x00u, 0x00u,
  0x90u, 0x00u, 0x00u,
  0x90u, 0x00u, 0x00u,
  0x90u, 0x00u, 0x00u,
  0x90u, 0x00u, 0x00u,
  0x90u, 0x00u, 0x00u,
  0xF0u, 0x00u, 0x00u
};

void bs_ui_set_net_meta(uint8_t net_mode, uint8_t has_rtc, uint32_t t1_sec) {
  g_ui_net_mode = net_mode;
  g_ui_has_rtc = has_rtc;
  g_ui_t1_sec = t1_sec;
}

void bs_ui_lock_charset(void) {
  /* Lock KERNAL case-switch bit only; NEVER overwrite $D018 in Hi-Res mode! */
  *(volatile uint8_t *)0x0291u = 0x80u;
}

static BS_UI80_NOINLINE void apply_scroll_regs(void) {
  *(volatile uint8_t *)0xD011u = bs_scroll_vic_d011(&g_scroll);
  *(volatile uint8_t *)0xD016u = bs_scroll_vic_d016(&g_scroll);
}

static BS_UI80_NOINLINE void sync_sprites(uint8_t upstream_https) {
  /* Sprite 1: right-edge scrollbar thumb / HTTPS status badge. */
  *(volatile uint8_t *)0xD002u = (uint8_t)(338u & 0xFFu);
  *(volatile uint8_t *)0xD003u = bs_scroll_thumb_y(&g_scroll);
  *(volatile uint8_t *)0xD028u =
      upstream_https ? BS_COLOR_LIGHTGREEN : BS_COLOR_CYAN;
  *(volatile uint8_t *)0xD010u =
      (uint8_t)((*(volatile uint8_t *)0xD010u & 0x01u) | 0x02u);
  *(volatile uint8_t *)0xD015u =
      (uint8_t)((*(volatile uint8_t *)0xD015u & 0x01u) | (g_spr_hidden ? 0x00u : 0x02u));
}

void bs_ui_set_scroll_mode(bs_scroll_mode_t mode) {
  g_scroll.mode = mode;
  g_scroll.yscroll_px = 0u;
  apply_scroll_regs();
}

void bs_ui_toggle_scroll_mode(void) {
  bs_ui_set_scroll_mode((g_scroll.mode == BS_SCROLL_SMOOTH)
                            ? BS_SCROLL_STANDARD
                            : BS_SCROLL_SMOOTH);
}

void bs_ui_toggle_horiz_scroll(void) {
  g_scroll.horiz_scroll = g_scroll.horiz_scroll ? 0u : 1u;
  g_scroll.left_col = 0u;
  g_scroll.xscroll_px = 0u;
  apply_scroll_regs();
}

uint8_t bs_ui_scroll_step_y(int8_t delta_px, bs_tab_t *tab, uint8_t line_count) {
  g_scroll.total_rows = (uint16_t)line_count;
  g_scroll.top_row = tab->scroll_row;
  if (bs_scroll_step_y(&g_scroll, delta_px) != 0) {
    tab->scroll_row = g_scroll.top_row;
    apply_scroll_regs();
    return 1u;
  }
  return 0u;
}

uint8_t bs_ui_scroll_step_x(int8_t delta_px) {
  if (bs_scroll_step_x(&g_scroll, delta_px) != 0) {
    apply_scroll_regs();
    return 1u;
  }
  return 0u;
}

uint8_t bs_ui_get_scroll_mode(void) {
  return (uint8_t)g_scroll.mode;
}

uint8_t bs_ui_get_horiz_scroll(void) {
  return g_scroll.horiz_scroll;
}

static BS_UI80_NOINLINE void append_str(char *dst, uint8_t max_len,
                                        const char *src) {
  uint8_t dlen = (uint8_t)strlen(dst);
  uint8_t i = 0u;
  while (src[i] != '\0' && (uint8_t)(dlen + 1u) < max_len) {
    dst[dlen++] = src[i++];
  }
  dst[dlen] = '\0';
}

BS_UI80_NOINLINE void bs_ui_append_u16(char *dst, uint8_t max_len,
                                       uint16_t val) {
  static const uint16_t kPow10[4] = {10000u, 1000u, 100u, 10u};
  uint8_t dlen = (uint8_t)strlen(dst);
  uint8_t started = 0u;
  uint8_t i;
  for (i = 0u; i < 4u; ++i) {
    uint8_t d = 0u;
    while (val >= kPow10[i]) {
      val = (uint16_t)(val - kPow10[i]);
      ++d;
    }
    if (d != 0u || started) {
      started = 1u;
      if ((uint8_t)(dlen + 1u) < max_len) {
        dst[dlen++] = (char)('0' + d);
      }
    }
  }
  if ((uint8_t)(dlen + 1u) < max_len) {
    dst[dlen++] = (char)('0' + val);
  }
  dst[dlen] = '\0';
}

static BS_UI80_NOINLINE void line_set(const char *src) {
  g_line[0] = '\0';
  append_str(g_line, 80u, src);
}

static BS_UI80_NOINLINE void line_add(const char *src) {
  append_str(g_line, 80u, src);
}

static BS_UI80_NOINLINE void line_u16(uint16_t val) {
  bs_ui_append_u16(g_line, 80u, val);
}

static BS_UI80_NOINLINE void line_ipv4(const uint8_t ip[4]) {
  uint8_t i;
  for (i = 0u; i < 4u; ++i) {
    if (i > 0u) {
      line_add(".");
    }
    line_u16((uint16_t)ip[i]);
  }
}

static BS_UI80_NOINLINE uint8_t styled_attr(uint8_t page_bg, uint8_t base_fg,
                                            uint8_t sty) {
  uint8_t fg = bs_style_resolve_fg(page_bg, base_fg, sty);
  return (sty & BS_STY_F_MARK) ? bs_hires_safe_attr(page_bg, fg)
                               : bs_hires_safe_attr(fg, page_bg);
}

static BS_UI80_NOINLINE void draw80_styled(uint8_t col80, uint8_t row,
                                           const char *s, uint8_t base_fg,
                                           uint8_t page_bg, uint8_t skip_cols,
                                           uint8_t doc_line) {
  uint8_t sty = 0u;
  uint8_t vis_col = 0u;
  uint8_t max_col = (skip_cols || col80 == 1u) ? (BS_HIRES_COLS - 1u) : BS_HIRES_COLS;
  uint8_t attr;
  uint8_t s0 = 1u, s1 = 0u;
  uint8_t sel_attr;
  if (row >= BS_HIRES_ROWS || s == NULL) {
    return;
  }
  if (doc_line != 0xFFu) {
    (void)bs_psel_row_bounds(doc_line, &s0, &s1);
  }
  sel_attr = bs_hires_safe_attr(BS_COLOR_BLACK, BS_COLOR_CYAN);
  attr = styled_attr(page_bg, base_fg, 0u);
  while (*s != '\0' && col80 < max_col) {
    uint8_t ch = (uint8_t)(*s++);
    uint8_t gr;
    if (ch < 0x20u) {
      sty = bs_style_apply_ctrl(sty, ch);
      attr = styled_attr(page_bg, base_fg, sty);
      continue;
    }
    if (vis_col < skip_cols) {
      ++vis_col;
      continue;
    }
    for (gr = 0u; gr < 8u; ++gr) {
      bs_hires_glyph_rows[gr] = bs_font4x8_row(ch, gr);
    }
    if (sty & BS_STY_ITALIC) {
      for (gr = 0u; gr < 3u; ++gr) {
        bs_hires_glyph_rows[gr] >>= 1;
      }
      for (gr = 5u; gr < 8u; ++gr) {
        bs_hires_glyph_rows[gr] = (uint8_t)((bs_hires_glyph_rows[gr] << 1) & 0x0Fu);
      }
    }
    if (sty & BS_STY_UNDERLINE) {
      bs_hires_glyph_rows[7] = 0x0Fu;
    }
    if (sty & BS_STY_STRIKE) {
      bs_hires_glyph_rows[3] = 0x0Fu;
    }
    bs_asm_hires_blit80(col80, row,
                        (vis_col >= s0 && vis_col <= s1) ? sel_attr : attr);
    ++col80;
    ++vis_col;
  }
}

static BS_UI80_NOINLINE void draw80(uint8_t col80, uint8_t row,
                                    const char *s, uint8_t fg, uint8_t bg) {
  draw80_styled(col80, row, s, fg, bg, 0u, 0xFFu);
}

static BS_UI80_NOINLINE void draw80_blk(uint8_t col80, uint8_t row,
                                        const char *s, uint8_t fg) {
  draw80(col80, row, s, fg, BS_COLOR_BLACK);
}

static BS_UI80_NOINLINE void fill_row_bg(uint8_t row, uint8_t fg, uint8_t bg) {
  bs_asm_hires_fill_row(row, bs_hires_safe_attr(fg, bg), 0x00u);
}

static BS_UI80_NOINLINE uint8_t poll_key(const bs_mouse_state_t *mouse) {
  uint8_t k;
  if (mouse != NULL && (mouse->left_down || mouse->right_down)) {
    return 0u;
  }
  k = bs_asm_kernal_getin();
  if (k == 0u || bs_is_case_switch_char(k)) {
    return 0u;
  }
  return k;
}

static BS_UI80_NOINLINE void ui_frame_tick(void) {
  bs_asm_wait_vblank();
  bs_ui_lock_charset();
  bs_sid_tick();
}

BS_UI80_NOINLINE void bs_ui_init(void) {
  uint8_t *spr1 = (uint8_t *)(BS_HIRES_SPRITE_RAM + 64u);

  bs_scroll_init(&g_scroll, BS_SCROLL_STANDARD, 25u, 80u);
  g_spr_hidden = 0u;

  /* Clear Bank 3 bitmap ($E000-$FF3F) and Screen RAM ($C800-$CBE7) first. */
  bs_asm_hires_clear(bs_hires_safe_attr(BS_COLOR_WHITE, BS_COLOR_BLACK));

  /* Setup Sprite 1 scrollbar thumb/padlock at $CC40 (ptr 49 at $CBF9). */
  memset(spr1, 0, 64u);
  memcpy(spr1, kThumbSprite, sizeof(kThumbSprite));
  *(volatile uint8_t *)(BS_HIRES_SPRITE_PTRS + 1u) = BS_HIRES_SPR1_PTR;
  *(volatile uint8_t *)0xD017u = 0x00u;
  *(volatile uint8_t *)0xD01Du = 0x00u;
  *(volatile uint8_t *)0xD01Cu = 0x00u;
  *(volatile uint8_t *)0xD01Bu = 0x00u;

  /* Switch CIA2 $DD00 to VIC-II Bank 3 ($C000-$FFFF) and enable 320x200 Hi-Res. */
  *(volatile uint8_t *)0xDD00u =
      (uint8_t)(*(volatile uint8_t *)0xDD00u & 0xFCu);
  *(volatile uint8_t *)0xD018u = 0x28u;
  *(volatile uint8_t *)0xD020u = BS_COLOR_BLUE;
  *(volatile uint8_t *)0xD021u = BS_COLOR_BLACK;
  apply_scroll_regs();
  sync_sprites(0u);
  bs_ui_lock_charset();
}

void bs_ui_shutdown_video(void) {
  *(volatile uint8_t *)0xD015u = 0x00u;
  *(volatile uint8_t *)0xD011u = 0x1Bu;
  *(volatile uint8_t *)0xD016u = 0x08u;
  *(volatile uint8_t *)0xD018u = 0x15u;
  *(volatile uint8_t *)0xDD00u =
      (uint8_t)((*(volatile uint8_t *)0xDD00u & 0xFCu) | 0x03u);
}

BS_UI80_NOINLINE void bs_ui_show_fullscreen_image(uint8_t is_koala, uint8_t bg_color) {
  *(volatile uint8_t *)0xD015u = 0x00u; /* hide sprites over artwork */
  *(volatile uint8_t *)0xDD00u =
      (uint8_t)(*(volatile uint8_t *)0xDD00u & 0xFCu); /* VIC Bank 3 */
  *(volatile uint8_t *)0xD018u = 0x28u; /* Screen $C800, Bitmap $E000 */
  *(volatile uint8_t *)0xD011u = 0x3Bu; /* BMM=1, DEN=1, RSEL=1 */
  if (is_koala) {
    *(volatile uint8_t *)0xD016u = 0x18u; /* MCM=1, CSEL=1 */
    *(volatile uint8_t *)0xD021u = (uint8_t)(bg_color & 0x0Fu);
    *(volatile uint8_t *)0xD020u = (uint8_t)(bg_color & 0x0Fu);
  } else {
    *(volatile uint8_t *)0xD016u = 0x08u; /* MCM=0, CSEL=1 */
    *(volatile uint8_t *)0xD020u = BS_COLOR_BLACK;
  }
}

void bs_ui_status_banner(const char *msg) {
  uint8_t row = (g_scroll.mode == BS_SCROLL_SMOOTH) ? 0u : 2u;
  fill_row_bg(row, BS_COLOR_YELLOW, BS_COLOR_BLUE);
  draw80(2u, row, msg, BS_COLOR_YELLOW, BS_COLOR_BLUE);
}

static BS_UI80_NOINLINE void render_tab_bar(const bs_tab_manager_t *mgr,
                                            uint8_t row) {
  uint8_t i;
  uint8_t x = 0u;
  const bs_tab_t *t = mgr->tabs;

  fill_row_bg(row, BS_COLOR_WHITE, BS_COLOR_BLUE);
  for (i = 0u; i < BS_MAX_TABS_HARD && x < 72u; ++i, ++t) {
    if (t->in_use) {
      uint8_t bg = (i == mgr->active_index) ? BS_COLOR_LIGHTBLUE : BS_COLOR_GRAY1;
      uint8_t fg = (i == mgr->active_index) ? BS_COLOR_WHITE : BS_COLOR_GRAY3;
      g_line[0] = '[';
      g_line[1] = (char)('1' + i);
      g_line[2] = ':';
      g_line[3] = t->unread ? '*' : '\0';
      g_line[4] = '\0';
      append_str(g_line, 14u, t->title);
      append_str(g_line, 15u, "]");
      draw80(x, row, g_line, fg, bg);
      x = (uint8_t)(x + 16u);
    }
  }
  draw80(72u, row, " [+] ", BS_COLOR_LIGHTGREEN, BS_COLOR_GRAY1);
}

static BS_UI80_NOINLINE void render_address_bar(const bs_tab_manager_t *mgr,
                                                uint8_t row) {
  const bs_tab_t *t = bs_tabs_at(mgr, mgr->active_index);
  const char *badge = "[HTTP]";
  uint8_t bfg = BS_COLOR_CYAN;

  if (t->interrupted) {
    badge = "[INT!]";
    bfg = BS_COLOR_ORANGE;
  } else if (t->kind == BS_TAB_BBS) {
    badge = "[BBS ]";
    bfg = BS_COLOR_YELLOW;
#ifndef BREADSURF_NO_TELNET
  } else if (t->kind == BS_TAB_GOPHER) {
    badge = "[GOPH]";
    bfg = BS_COLOR_LIGHTBLUE;
  } else if (t->kind == BS_TAB_FTP) {
    badge = "[FTP ]";
    bfg = BS_COLOR_ORANGE;
#endif
  } else if (t->upstream_https) {
    badge = "[TLS ]";
    bfg = BS_COLOR_LIGHTGREEN;
  }

  fill_row_bg(row, BS_COLOR_WHITE, BS_COLOR_GRAY1);
  draw80(0u, row, badge, bfg, BS_COLOR_GRAY1);
  if (mgr->loading) {
    g_line[0] = '\0';
    append_str(g_line, 63u, t->url);
    draw80(7u, row, g_line, BS_COLOR_WHITE, BS_COLOR_GRAY1);
    draw80(70u, row, " [STOP] ", BS_COLOR_WHITE, BS_COLOR_RED);
  } else {
    draw80(7u, row, t->url, BS_COLOR_WHITE, BS_COLOR_GRAY1);
  }
}

static BS_UI80_NOINLINE void render_status_bar(const bs_tab_manager_t *mgr) {
  const bs_extmem_info_t *ext = bs_extmem_info();
  const char *ext_tag = (ext->type == BS_EXTMEM_REU) ? "REU" :
                        (ext->type == BS_EXTMEM_GEORAM) ? "GEO" : "64K";
  const char *nic_tag = (bs_net_nic_type() == BS_NIC_RRNET) ? "RRN" :
                        (bs_net_nic_type() == BS_NIC_TFE) ? "TFE" :
                        (bs_net_nic_type() == BS_NIC_SLIP) ? "SLP" : "OFF";

  fill_row_bg(24u, BS_COLOR_WHITE, BS_COLOR_BLUE);
  line_set(" 80c ");
  line_add((g_scroll.mode == BS_SCROLL_SMOOTH) ? "SMTH" : "STD");
  line_add(g_scroll.horiz_scroll ? " SCRL " : " WRAP ");
  line_add(ext_tag);
  line_add(":");
  line_u16(ext->size_kb);
  line_add("K ");
  line_add(nic_tag);
  line_add(" T:");
  line_u16((uint16_t)mgr->tab_count);
  line_add("/");
  line_u16((uint16_t)mgr->max_tabs);
  line_add(" SID:");
  line_add(bs_sid_is_muted()
               ? "OFF"
               : (bs_sid_music_is_playing() ? "MUS" : "ON"));
  line_add(" W=40c");
  draw80(0u, 24u, g_line, BS_COLOR_WHITE, BS_COLOR_BLUE);
}

static BS_UI80_NOINLINE void render_doc_lines(const bs_tab_t *t,
                                              const bs_page_doc_t *doc,
                                              uint8_t vp_start,
                                              uint8_t vp_rows,
                                              uint8_t page_bg) {
  uint8_t r;
  uint16_t start = t->scroll_row;
  uint8_t skip = g_scroll.horiz_scroll ? g_scroll.left_col : 0u;
  for (r = 0u; r < vp_rows; ++r) {
    uint16_t idx = start + r;
    uint8_t fg;
    uint8_t k;
    if (idx >= doc->line_count) {
      break;
    }
    fg = (uint8_t)(doc->line_colors[idx] & 0x0Fu);
    if (page_bg != BS_COLOR_BLACK) {
      if (fg == BS_COLOR_WHITE) {
        fg = bs_style_theme_body(page_bg);
      } else if (fg == BS_COLOR_YELLOW) {
        fg = bs_style_theme_heading(page_bg);
      }
    }
    for (k = 0u; k < doc->link_count; ++k) {
      if (doc->links[k].line == idx) {
        fg = bs_visited_check(doc->links[k].href)
                 ? bs_style_theme_visited(page_bg)
                 : bs_style_theme_link(page_bg);
        break;
      }
    }
    draw80_styled(1u, (uint8_t)(vp_start + r), doc->lines[idx], fg, page_bg, skip, (uint8_t)idx);
    bs_mouse_hw_service();
  }
}

static BS_UI80_NOINLINE void render_viewport(const bs_tab_manager_t *mgr,
                                             const bs_page_doc_t *doc,
                                             uint8_t doc_tab_index,
                                             uint8_t vp_start,
                                             uint8_t vp_rows) {
  const bs_tab_t *t = bs_tabs_at(mgr, mgr->active_index);
  const bs_extmem_info_t *ext = bs_extmem_info();
  uint8_t is_web_doc = (uint8_t)(
      doc != NULL && doc->loaded && doc_tab_index == mgr->active_index &&
      (t->kind == BS_TAB_WEB ||
       (t->kind == BS_TAB_BBS && strcmp(t->url, "about:bbs") != 0)));
  uint8_t page_bg = is_web_doc ? (uint8_t)(doc->page_bg & 0x0Fu) : BS_COLOR_BLACK;
  uint8_t r;

  for (r = 0u; r < vp_rows; ++r) {
    fill_row_bg((uint8_t)(vp_start + r), bs_style_theme_body(page_bg), page_bg);
    bs_mouse_hw_service();
  }
  if (g_scroll.horiz_scroll) {
    uint8_t hrow = (uint8_t)(vp_start + vp_rows);
    uint8_t pos = (uint8_t)(2u + (g_scroll.left_col & 0x3Fu));
    if (pos > 74u) {
      pos = 74u;
    }
    fill_row_bg(hrow, BS_COLOR_CYAN, BS_COLOR_GRAY1);
    draw80(0u, hrow, "<", BS_COLOR_WHITE, BS_COLOR_GRAY1);
    draw80(pos, hrow, "===", BS_COLOR_YELLOW, BS_COLOR_GRAY1);
    draw80(78u, hrow, ">", BS_COLOR_WHITE, BS_COLOR_GRAY1);
  }

  if (is_web_doc) {
    g_scroll.total_rows = doc->line_count;
    render_doc_lines(t, doc, vp_start, vp_rows, page_bg);
    return;
  }

  g_scroll.total_rows = 25u;

  if (t->kind == BS_TAB_BBS) {
    draw80_blk(2u, (uint8_t)(vp_start + 1u), "BreadSurf BBS Dir",
               BS_COLOR_YELLOW);
    draw80_blk(2u, (uint8_t)(vp_start + 3u),
               "[W] 40c Telnet BBS", BS_COLOR_LIGHTBLUE);
    return;
  }

  if (t->kind == BS_TAB_ABOUT) {
    const bs_net_cfg_t *ncfg = bs_net_config_ptr();
    extern uint8_t g_cookies_ovl_ready;
    draw80_blk(2u, (uint8_t)(vp_start + 1u), "BreadSurf 80c Cache",
               BS_COLOR_YELLOW);
    line_set((g_scroll.mode == BS_SCROLL_SMOOTH) ? "SMTH " : "STD ");
    line_add(g_scroll.horiz_scroll ? "SCRL RAM:" : "WRAP RAM:");
    line_u16(ext->size_kb);
    line_add("K C:");
    line_u16((uint16_t)bs_cache_entry_count());
    line_add(" H:");
    line_u16(bs_cache_hit_count());
    line_add(" Ck:");
    if (g_cookies_ovl_ready) {
      line_u16((uint16_t)bs_cookie_count());
    } else {
      line_add("REU");
    }
    draw80_blk(2u, (uint8_t)(vp_start + 3u), g_line, BS_COLOR_CYAN);
    line_set(g_ui_net_mode ? "STATIC" : "DHCP");
    line_add(g_ui_has_rtc ? "(RTC) IP:" : "(Jif) IP:");
    line_ipv4(ncfg->ip);
    line_add(" GW:");
    line_ipv4(ncfg->gateway);
    line_add(" DNS:");
    line_ipv4(ncfg->dns);
    draw80_blk(2u, (uint8_t)(vp_start + 5u), g_line, BS_COLOR_LIGHTGREEN);
    line_set("T1:");
    line_u16((uint16_t)(g_ui_t1_sec > 65535u ? 65535u : g_ui_t1_sec));
    line_add("s [D]DHCP [W]40c");
    draw80_blk(2u, (uint8_t)(vp_start + 7u), g_line, BS_COLOR_GRAY3);
    return;
  }

  {
    static const struct {
      uint8_t off;
      uint8_t fg;
      const char *txt;
    } kWelcome80[6] = {
        {1u, BS_COLOR_YELLOW, "BreadSurf 64 80c"},
        {3u, BS_COLOR_WHITE, "[L]URL [R]Rel [W]40c [D]DHCP"},
        {5u, BS_COLOR_LIGHTGREEN, "[1-4]Tab [+]New [X]Cls [B]BBS [C]Cache"},
        {7u, BS_COLOR_CYAN, "[S]Smth [H]Hrz [I]Img [F7]Menu [U]Mus [M]Mute"},
        {9u, BS_COLOR_GRAY3, "Up/Dn Scr Lt/Rt Hist/Pan [Q]Quit"},
        {11u, BS_COLOR_LIGHTBLUE, "URL:"}
    };
    uint8_t wi;
    for (wi = 0u; wi < 6u; ++wi) {
      draw80_blk(2u, (uint8_t)(vp_start + kWelcome80[wi].off),
                 kWelcome80[wi].txt, kWelcome80[wi].fg);
    }
    draw80_blk(7u, (uint8_t)(vp_start + 11u), t->url, BS_COLOR_WHITE);
  }
}

BS_UI80_NOINLINE void bs_ui_render(const bs_tab_manager_t *mgr,
                                   const bs_page_doc_t *doc,
                                   uint8_t doc_tab_index) {
  uint8_t vp_rows = bs_scroll_viewport_rows(&g_scroll);
  uint8_t vp_start;

  bs_ui_lock_charset();
  if (g_scroll.mode == BS_SCROLL_SMOOTH) {
    vp_start = 0u;
    render_viewport(mgr, doc, doc_tab_index, vp_start, vp_rows);
    fill_row_bg(20u, BS_COLOR_BLACK, BS_COLOR_BLACK);
    fill_row_bg(21u, BS_COLOR_BLACK, BS_COLOR_BLACK);
    render_tab_bar(mgr, 22u);
    render_address_bar(mgr, 23u);
  } else {
    vp_start = 2u;
    render_tab_bar(mgr, 0u);
    render_address_bar(mgr, 1u);
    render_viewport(mgr, doc, doc_tab_index, vp_start, vp_rows);
  }
  render_status_bar(mgr);
  apply_scroll_regs();
  sync_sprites(bs_tabs_at(mgr, mgr->active_index)->upstream_https);
}

BS_UI80_NOINLINE uint8_t bs_ui_show_context_menu(const bs_tab_manager_t *mgr,
                                                 bs_mouse_state_t *mouse) {
  static const char *kItems[CTX_ITEMS] = {
      " Back       [<] ",
      " Forward    [>] ",
      " Reload     [R] ",
      " Renew DHCP [D] ",
      " New Web    [+] ",
      " BBS Dir    [B] ",
      " Cache      [C] ",
      " SID Music  [U] ",
      " Mute SID   [M] ",
      " Close Tab  [X] "
  };
  uint8_t x0 = 30u;
  uint8_t y0 = 5u;
  uint8_t r;
  uint8_t sel = 2u;
  uint8_t prev_sel = 0xFFu;
  uint8_t result = 0xFFu;
  uint8_t raw_key;
  uint8_t can_back = bs_tabs_can_back(mgr, mgr->active_index);
  uint8_t can_fwd = bs_tabs_can_forward(mgr, mgr->active_index);

  if (can_back) {
    sel = 0u;
  } else if (can_fwd) {
    sel = 1u;
  }

  g_spr_hidden = 1u;
  sync_sprites(bs_tabs_at(mgr, mgr->active_index)->upstream_https);

  draw80(x0, y0, "+--------------+", BS_COLOR_WHITE, BS_COLOR_GRAY1);
  draw80(x0, (uint8_t)(y0 + CTX_ITEMS + 1u), "+--------------+",
         BS_COLOR_WHITE, BS_COLOR_GRAY1);

  for (;;) {
    if (sel != prev_sel) {
      for (r = 0u; r < CTX_ITEMS; ++r) {
        uint8_t disabled = (uint8_t)((r == 0u && !can_back) || (r == 1u && !can_fwd));
        uint8_t bg = (r == sel) ? BS_COLOR_LIGHTBLUE : BS_COLOR_GRAY1;
        uint8_t fg = (r == sel) ? BS_COLOR_WHITE
                                : (disabled ? BS_COLOR_GRAY2 : BS_COLOR_GRAY3);
        draw80(x0, (uint8_t)(y0 + 1u + r), kItems[r], fg, bg);
      }
      prev_sel = sel;
    }

    ui_frame_tick();

    if (mouse != NULL) {
      bs_mouse_hw_poll(mouse);
      if (mouse->left_clicked || mouse->right_clicked) {
        uint8_t mrow = (uint8_t)(mouse->y >> 3);
        if (mrow >= (uint8_t)(y0 + 1u) && mrow < (uint8_t)(y0 + 1u + CTX_ITEMS)) {
          result = (uint8_t)(mrow - (y0 + 1u));
        }
        break;
      }
    }

    raw_key = poll_key(mouse);
    if (raw_key != 0u) {
      uint8_t ak = bs_petscii_to_ascii(raw_key);
      if (raw_key == BS_KEY_CURS_DOWN || ak == 'j') {
        sel = (sel + 1u >= CTX_ITEMS) ? 0u : (uint8_t)(sel + 1u);
      } else if (raw_key == BS_KEY_CURS_UP || ak == 'k') {
        sel = (sel == 0u) ? (uint8_t)(CTX_ITEMS - 1u) : (uint8_t)(sel - 1u);
      } else if (raw_key == BS_KEY_ENTER) {
        result = sel;
        break;
      } else if (raw_key == BS_KEY_STOP || raw_key == BS_KEY_ESC) {
        result = 0xFFu;
        break;
      }
    }
  }

  g_spr_hidden = 0u;
  sync_sprites(bs_tabs_at(mgr, mgr->active_index)->upstream_https);
  return result;
}

BS_UI80_NOINLINE uint8_t bs_ui_edit_address_bar(bs_tab_manager_t *mgr,
                                                bs_mouse_state_t *mouse) {
  uint8_t bar_row = (g_scroll.mode == BS_SCROLL_SMOOTH) ? 23u : 1u;
  uint8_t dirty = 1u;
  uint8_t start = 0u;

  bs_edit_start_addr(bs_tabs_at(mgr, mgr->active_index)->url);

  for (;;) {
    uint8_t act;
    if (dirty) {
      uint8_t i, lo, hi;
      if (g_ed.cursor < start) {
        start = g_ed.cursor;
      } else if (g_ed.cursor > (uint8_t)(start + 70u)) {
        start = (uint8_t)(g_ed.cursor - 70u);
      }
      bs_edit_sel_range_g(&lo, &hi);
      fill_row_bg(bar_row, BS_COLOR_WHITE, BS_COLOR_BLUE);
      draw80(0u, bar_row, "[GO> ]", BS_COLOR_YELLOW, BS_COLOR_BLUE);
      draw80(7u, bar_row, g_addr_buf + start, BS_COLOR_WHITE, BS_COLOR_BLUE);
      {
        uint8_t v0, v1;
        if (lo == hi) {
          v0 = (uint8_t)(g_ed.cursor - start);
          g_line[0] = (g_ed.cursor < g_ed.len) ? g_addr_buf[g_ed.cursor] : '_';
          g_line[1] = '\0';
        } else {
          v0 = (lo > start) ? (uint8_t)(lo - start) : 0u;
          v1 = (hi > start) ? (uint8_t)(hi - start) : 0u;
          if (v1 > 71u) v1 = 71u;
          for (i = v0; i < v1; ++i) {
            g_line[i - v0] = g_addr_buf[start + i];
          }
          g_line[v1 > v0 ? (uint8_t)(v1 - v0) : 0u] = '\0';
        }
        draw80((uint8_t)(7u + v0), bar_row, g_line, BS_COLOR_BLACK,
               (lo == hi) ? BS_COLOR_YELLOW : BS_COLOR_CYAN);
      }
      dirty = 0u;
    }

    ui_frame_tick();
    act = bs_edit_poll_step(poll_key(mouse), bar_row, start);
    if (act == 1u) {
      dirty = 1u;
    } else if (act == 2u) {
      if (bs_addr_commit_url(mgr, g_addr_buf)) {
        g_scroll.top_row = 0u;
        g_scroll.yscroll_px = 0u;
        bs_sid_play(BS_SFX_UI_CLICK);
        return 1u;
      }
      bs_sid_play(BS_SFX_ERROR);
    } else if (act == 3u) {
      render_address_bar(mgr, bar_row);
      return 0u;
    }
  }
}
