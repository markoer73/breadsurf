/*
 * BreadSurf 128 - C128 MOS 8563/8568 VDC 80-Column UI Renderer (2 MHz)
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
 * @file c128_vdc_ui.c
 * @brief Native 80x25 MOS 8563/8568 VDC UI shell for BREADSURF128 running at
 *        2 MHz ($D030=$01) with VIC-II blanked ($D011 DEN=0). Zero bytes of
 *        main RAM are spent on screen or bitmap buffers; styling uses hardware
 *        VDC RGBI colors, hardware underline, hardware blink, hardware reverse
 *        (<mark>), and hardware alternate-charset switching.
 */

#include "breadsurf/c64_ui.h"

#include "breadsurf/bbs_phonebook.h"
#include "breadsurf/bs_clip.h"
#include "breadsurf/c128_vdc.h"
#include "breadsurf/c64_hw.h"
#include "breadsurf/c64_vdc.h"
#include "breadsurf/cookies.h"
#include "breadsurf/extmem.h"
#include "breadsurf/net_ip.h"
#include "breadsurf/page_cache.h"
#include "breadsurf/sid_sfx.h"
#include "breadsurf/style_palette.h"
#include "breadsurf/url.h"

#include <stddef.h>
#include <string.h>

#define VDC_SCREEN_BASE 0x0000u
#define VDC_COLS        80u

#define CTX_W     24u
#define CTX_ITEMS 10u

static uint8_t g_row_sc[VDC_COLS];
static uint8_t g_row_at[VDC_COLS];
static char g_line[81];
extern bs_url_t g_shared_url;
#define g_addr_parsed g_shared_url

static uint8_t g_vdc_vram_kb = BS_VDC_VRAM_16K;
static uint8_t g_vdc_interlace = 0u;
static uint8_t g_vdc_rows = 25u;
static uint16_t g_vdc_attr_base = 0x0800u;
static uint8_t g_ui_net_mode = 0u;
static uint8_t g_ui_has_rtc = 0u;
static uint32_t g_ui_t1_sec = 0u;

void bs_ui_set_net_meta(uint8_t net_mode, uint8_t has_rtc, uint32_t t1_sec) {
  g_ui_net_mode = net_mode;
  g_ui_has_rtc = has_rtc;
  g_ui_t1_sec = t1_sec;
}

void bs_ui_lock_charset(void) {
  *(volatile uint8_t *)0x0291u = 0x80u;
}

static uint8_t poll_key(const bs_mouse_state_t *mouse) {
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

static void append_str(char *dst, uint8_t max_len, const char *src) {
  uint8_t dlen = (uint8_t)strlen(dst);
  uint8_t i = 0u;
  while (src[i] != '\0' && (uint8_t)(dlen + 1u) < max_len) {
    dst[dlen++] = src[i++];
  }
  dst[dlen] = '\0';
}

void bs_ui_append_u16(char *dst, uint8_t max_len, uint16_t val) {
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

#if defined(__clang__)
#define BS_VDC_NOINLINE __attribute__((noinline))
#else
#define BS_VDC_NOINLINE
#endif

static BS_VDC_NOINLINE void vdc_flush_row(uint8_t row) {
  uint16_t off = (uint16_t)row * VDC_COLS;
  bs_vdc_write_bytes((uint16_t)(VDC_SCREEN_BASE + off), g_row_sc, VDC_COLS);
  bs_vdc_write_bytes((uint16_t)(g_vdc_attr_base + off), g_row_at, VDC_COLS);
}

static BS_VDC_NOINLINE void vdc_row_fill(uint8_t c64_color, uint8_t flags) {
  uint8_t attr = bs_vdc_attr_byte(c64_color, flags);
  memset(g_row_sc, 0x20u, VDC_COLS);
  memset(g_row_at, attr, VDC_COLS);
}

static BS_VDC_NOINLINE void vdc_row_put(uint8_t col, const char *text,
                                        uint8_t c64_color, uint8_t flags,
                                        uint8_t max_chars) {
  uint8_t i = 0u;
  while (text[i] != '\0' && i < max_chars && (uint8_t)(col + i) < VDC_COLS) {
    uint8_t attr = 0u;
    g_row_sc[col + i] =
        bs_vdc_encode_text_cell((uint8_t)text[i], c64_color, flags, &attr);
    g_row_at[col + i] = attr;
    ++i;
  }
}

static BS_VDC_NOINLINE void vdc_line_row(uint8_t row, uint8_t col,
                                         const char *text, uint8_t c64_color,
                                         uint8_t flags) {
  vdc_row_fill(c64_color, flags);
  vdc_row_put(col, text, c64_color, flags, (uint8_t)(VDC_COLS - col));
  vdc_flush_row(row);
}

static void vdc_draw_styled_row(uint8_t row, const char *text,
                                uint8_t base_col, uint8_t page_bg,
                                uint16_t doc_line) {
  uint8_t col = 0u;
  uint8_t cur_style = 0u;
  uint8_t i = 0u;
  uint8_t s0 = 1u, s1 = 0u;

  if (doc_line != 0xFFFFu) {
    (void)bs_psel_row_bounds((uint8_t)doc_line, &s0, &s1);
  }
  vdc_row_fill(base_col, 0u);
  while (text[i] != '\0' && col < VDC_COLS) {
    uint8_t ch = (uint8_t)text[i++];
    if (ch < 0x20u) {
      cur_style = bs_style_apply_ctrl(cur_style, ch);
      continue;
    }
    {
      uint8_t fg = bs_style_resolve_fg(page_bg, base_col, cur_style);
      uint8_t flags = 0u;
      uint8_t attr = 0u;
      if (cur_style & BS_STY_ITALIC) {
        flags |= BS_VDC_ATTR_ALT_CHARSET;
      }
      if (cur_style & (BS_STY_UNDERLINE | BS_STY_STRIKE)) {
        flags |= BS_VDC_ATTR_UNDERLINE;
      }
      if (cur_style & BS_STY_F_MARK) {
        flags |= BS_VDC_ATTR_REVERSE;
      }
      if (col >= s0 && col <= s1) {
        flags ^= BS_VDC_ATTR_REVERSE;
        fg = BS_COLOR_CYAN;
      }
      g_row_sc[col] = bs_vdc_encode_text_cell(ch, fg, flags, &attr);
      g_row_at[col] = attr;
      ++col;
    }
  }
  vdc_flush_row(row);
}

static void apply_text_mode(void) {
  uint8_t regs[BS_VDC_REG_COUNT];
  uint16_t cells = g_vdc_interlace ? 4000u : 2000u;
  g_vdc_rows = g_vdc_interlace ? 50u : 25u;
  g_vdc_attr_base = g_vdc_interlace ? 0x1000u : 0x0800u;
  bs_vdc_text_init_regs_mode(regs, g_vdc_interlace);
  bs_vdc_apply_regs(regs);
  bs_vdc_fill_vram(VDC_SCREEN_BASE, 0x20u, cells);
  bs_vdc_fill_vram(g_vdc_attr_base, bs_vdc_attr_byte(BS_COLOR_WHITE, 0u), cells);
  bs_mouse_hw_sync_vdc();
}

void bs_ui_init(void) {
  bs_ui_lock_charset();
  g_vdc_vram_kb = bs_vdc_detect() ? bs_vdc_detect_vram_kb() : BS_VDC_VRAM_16K;
  g_vdc_interlace = 0u;
  bs_vdc_enable_2mhz_blank_vic();
  apply_text_mode();
}

uint8_t bs_ui_vdc_set_interlace(uint8_t on) {
  if (on != 0u && g_vdc_vram_kb != BS_VDC_VRAM_64K) {
    return 0u;
  }
  g_vdc_interlace = on ? 1u : 0u;
  apply_text_mode();
  return 1u;
}

uint8_t bs_ui_vdc_rows(void) {
  return g_vdc_rows;
}

uint8_t bs_ui_vdc_vram_kb(void) {
  return g_vdc_vram_kb;
}

void bs_ui_vdc_show_bitmap(uint8_t interlaced, uint8_t bg_rgbi) {
  uint8_t regs[BS_VDC_REG_COUNT];
  uint8_t mode = (interlaced && g_vdc_vram_kb == BS_VDC_VRAM_64K)
                     ? BS_VDC_MODE_640X400I
                     : BS_VDC_MODE_640X200;
  bs_vdc_bitmap_init_regs(regs, mode, g_vdc_vram_kb);
  regs[26] = (uint8_t)(0xF0u | (bg_rgbi & 0x0Fu));
  bs_vdc_apply_regs(regs);
}

void bs_ui_vdc_restore_text(void) {
  apply_text_mode();
}

void bs_ui_shutdown_video(void) {
  /* Restore 1 MHz and unblank VIC-II before exit or chain-load. */
  *(volatile uint8_t *)0xD030u = 0x00u;
  *(volatile uint8_t *)0xD011u = (uint8_t)(*(volatile uint8_t *)0xD011u | 0x10u);
  *(volatile uint8_t *)0x0291u = 0x00u;
}

void bs_ui_status_banner(const char *msg) {
  vdc_line_row(2u, 1u, msg, BS_COLOR_YELLOW, 0u);
}

static void line_add(const char *s) { append_str(g_line, sizeof(g_line), s); }
static void line_set(const char *s) { g_line[0] = '\0'; line_add(s); }
static void line_u16(uint16_t v) { bs_ui_append_u16(g_line, sizeof(g_line), v); }
static void line_ipv4(const uint8_t ip[4]) {
  uint8_t i;
  for (i = 0u; i < 4u; ++i) {
    if (i > 0u) line_add(".");
    line_u16((uint16_t)ip[i]);
  }
}

static void render_tab_bar(const bs_tab_manager_t *mgr) {
  uint8_t i;
  uint8_t col = 0u;
  const bs_tab_t *t = mgr->tabs;
  vdc_row_fill(BS_COLOR_BLUE, BS_VDC_ATTR_REVERSE);
  for (i = 0u; i < BS_MAX_TABS_HARD && col < 72u; ++i, ++t) {
    if (!t->in_use) {
      continue;
    }
    g_line[0] = (char)('1' + i);
    g_line[1] = ':';
    g_line[2] = '\0';
    if (t->unread) line_add("*");
    line_add(t->title);
    {
      uint8_t is_act = (i == mgr->active_index) ? 1u : 0u;
      uint8_t fg = is_act ? BS_COLOR_WHITE : BS_COLOR_CYAN;
      uint8_t fl = is_act ? BS_VDC_ATTR_REVERSE : 0u;
      vdc_row_put(col, g_line, fg, fl, 14u);
      col = (uint8_t)(col + 15u);
    }
  }
  vdc_row_put(75u, "[+]", BS_COLOR_LIGHTGREEN, BS_VDC_ATTR_REVERSE, 3u);
  vdc_flush_row(0u);
}

static void render_address_bar(const bs_tab_manager_t *mgr) {
  const bs_tab_t *t = bs_tabs_at(mgr, mgr->active_index);
  vdc_row_fill(BS_COLOR_GRAY3, BS_VDC_ATTR_REVERSE);
  if (mgr->loading) {
    vdc_row_put(0u, "[STOP]", BS_COLOR_LIGHTRED, BS_VDC_ATTR_REVERSE, 6u);
  } else if (t->upstream_https) {
    vdc_row_put(0u, "[TLS] ", BS_COLOR_LIGHTGREEN, BS_VDC_ATTR_REVERSE, 6u);
  } else {
    vdc_row_put(0u, "[HTTP]", BS_COLOR_CYAN, BS_VDC_ATTR_REVERSE, 6u);
  }
  vdc_row_put(7u, t->url, BS_COLOR_WHITE, BS_VDC_ATTR_REVERSE, 72u);
  vdc_flush_row(1u);
}

static void render_status_bar(const bs_tab_manager_t *mgr) {
  const bs_extmem_info_t *em = bs_extmem_info();
  bs_nic_type_t nic = bs_net_nic_type();
  const char *nic_s = (nic == BS_NIC_RRNET) ? "RRN" :
                      (nic == BS_NIC_TFE) ? "TFE" :
                      (nic == BS_NIC_SLIP) ? "SLP" : "OFF";
  line_set("VDC:");
  line_u16((uint16_t)g_vdc_vram_kb);
  line_add(g_vdc_interlace ? "K 80x50i | " : "K 2MHz | ");
  line_add((em->type == BS_EXTMEM_REU) ? "REU:" :
           (em->type == BS_EXTMEM_GEORAM) ? "GEO:" :
           (em->type == BS_EXTMEM_C128_BANK1) ? "BNK1:" : "128K:");
  line_u16(em->size_kb);
  line_add("K | ");
  line_add(nic_s);
  line_add(" | T:");
  line_u16((uint16_t)mgr->tab_count);
  line_add("/");
  line_u16((uint16_t)mgr->max_tabs);
  line_add(" | Ck:");
  line_u16((uint16_t)bs_cookie_count());
  line_add(" | SID:");
  line_add(bs_sid_is_muted() ? "OFF" : (bs_sid_music_is_playing() ? "MUS" : "ON"));
  line_add(" | I=50r W=40c");

  vdc_line_row((uint8_t)(g_vdc_rows - 1u), 1u, g_line, BS_COLOR_WHITE,
               BS_VDC_ATTR_REVERSE);
}

static void render_about_cache(const bs_tab_manager_t *mgr) {
  bs_net_cfg_t nc;
  uint8_t r;
  bs_net_get_config(&nc);
  for (r = 2u; r <= 23u; ++r) {
    vdc_row_fill(BS_COLOR_WHITE, 0u);
    vdc_flush_row(r);
  }
  vdc_line_row(3u, 1u, "BreadSurf 128 VDC - Hardware, Cache & Net",
               BS_COLOR_YELLOW, BS_VDC_ATTR_UNDERLINE);

  line_set("CPU: 8502 @ 2MHz | VDC VRAM: ");
  line_u16((uint16_t)g_vdc_vram_kb);
  line_add("K");
  vdc_line_row(5u, 1u, g_line, BS_COLOR_LIGHTGREEN, 0u);

  line_set("Cache: ");
  line_u16((uint16_t)bs_cache_entry_count());
  line_add(" pg Hits:");
  line_u16(bs_cache_hit_count());
  line_add(" Mode:");
  line_add(g_ui_net_mode ? "STATIC" : "DHCP");
  line_add(g_ui_has_rtc ? "(RTC)" : "(Jiffy)");
  vdc_line_row(7u, 1u, g_line, BS_COLOR_CYAN, 0u);

  line_set("IP: ");
  line_ipv4(nc.ip);
  line_add("  DNS: ");
  line_ipv4(nc.dns);
  if (g_ui_t1_sec > 0u) {
    line_add("  T1:");
    line_u16((uint16_t)g_ui_t1_sec);
    line_add("s");
  }
  vdc_line_row(9u, 1u, g_line, BS_COLOR_WHITE, 0u);
  (void)mgr;
}

static void render_welcome_or_bbs(const bs_tab_t *t) {
  uint8_t r;
  for (r = 2u; r <= 23u; ++r) {
    vdc_row_fill(BS_COLOR_WHITE, 0u);
    vdc_flush_row(r);
  }
  if (t->kind == BS_TAB_BBS) {
    uint8_t count = bs_bbs_count();
    uint8_t i;
    vdc_line_row(3u, 1u, "BreadSurf 128 — Embedded Commodore BBS Phonebook",
                 BS_COLOR_YELLOW, BS_VDC_ATTR_UNDERLINE);
    for (i = 0u; i < count && (uint8_t)(5u + i) <= 22u; ++i) {
      const bs_bbs_entry_t *e = bs_bbs_get(i);
      if (e != NULL) {
        g_line[0] = '[';
        g_line[1] = (char)('1' + i);
        g_line[2] = ']';
        g_line[3] = ' ';
        g_line[4] = '\0';
        append_str(g_line, sizeof(g_line), e->name);
        append_str(g_line, sizeof(g_line), "  (");
        append_str(g_line, sizeof(g_line), e->host);
        append_str(g_line, sizeof(g_line), ")");
        vdc_line_row((uint8_t)(5u + i), 2u, g_line, BS_COLOR_CYAN, 0u);
      }
    }
    return;
  }

  vdc_line_row(3u, 1u, "Welcome to BreadSurf 128 VDC (2 MHz)",
               BS_COLOR_YELLOW, BS_VDC_ATTR_UNDERLINE);
  vdc_line_row(5u, 2u, "[L] URL  [R] Reload  [D] DHCP/Setup  [P] Protocols  [W] 40c",
               BS_COLOR_WHITE, 0u);
  vdc_line_row(7u, 2u, "[1-8] Tabs  [+] New  [B] BBS  [C] Cache  [F7] Menu",
               BS_COLOR_CYAN, 0u);
  vdc_line_row(9u, 2u, "[U] Music  [M] Mute  [I] 80x50i  [X] Close  [Q] Exit",
               BS_COLOR_LIGHTGREEN, 0u);
}

void bs_ui_render(const bs_tab_manager_t *mgr, const bs_page_doc_t *doc,
                  uint8_t doc_tab_index) {
  const bs_tab_t *t = bs_tabs_at(mgr, mgr->active_index);
  uint8_t bg_rgbi = 0u;

  if (doc != NULL && doc->loaded && doc_tab_index == mgr->active_index &&
      t->kind == BS_TAB_WEB) {
    bg_rgbi = bs_vdc_color_to_rgbi(doc->page_bg);
  }
  bs_vdc_write_reg(26u, (uint8_t)(0xF0u | bg_rgbi));

  render_tab_bar(mgr);
  render_address_bar(mgr);

  if (t->kind == BS_TAB_ABOUT) {
    render_about_cache(mgr);
  } else if (doc != NULL && doc->loaded && doc_tab_index == mgr->active_index) {
    uint8_t row;
    uint8_t doc_rows = (uint8_t)(g_vdc_rows - 3u);
    for (row = 0u; row < doc_rows; ++row) {
      uint16_t idx = (uint16_t)(t->scroll_row + row);
      if (idx < doc->line_count) {
        vdc_draw_styled_row((uint8_t)(2u + row), doc->lines[idx],
                            doc->line_colors[idx], doc->page_bg, idx);
      } else {
        vdc_row_fill(BS_COLOR_WHITE, 0u);
        vdc_flush_row((uint8_t)(2u + row));
      }
    }
  } else {
    render_welcome_or_bbs(t);
  }

  render_status_bar(mgr);
}

static void vdc_draw_box_slice(uint8_t row, uint8_t col0, uint8_t width,
                               const char *text, uint8_t fg, uint8_t flags,
                               uint8_t border_fg) {
  uint8_t sc[28];
  uint8_t at[28];
  uint8_t i;
  uint8_t b_attr = 0u;
  uint16_t off = (uint16_t)row * VDC_COLS + col0;

  if (width > 28u) {
    width = 28u;
  }
  sc[0] = bs_vdc_encode_text_cell((uint8_t)'|', border_fg, 0u, &b_attr);
  at[0] = b_attr;
  for (i = 1u; i + 1u < width; ++i) {
    uint8_t attr = 0u;
    sc[i] = bs_vdc_encode_text_cell((uint8_t)' ', fg, flags, &attr);
    at[i] = attr;
  }
  i = 0u;
  while (text[i] != '\0' && (uint8_t)(i + 3u) < width) {
    uint8_t attr = 0u;
    sc[2u + i] = bs_vdc_encode_text_cell((uint8_t)text[i], fg, flags, &attr);
    at[2u + i] = attr;
    ++i;
  }
  sc[width - 1u] = bs_vdc_encode_text_cell((uint8_t)'|', border_fg, 0u, &b_attr);
  at[width - 1u] = b_attr;
  bs_vdc_write_bytes((uint16_t)(VDC_SCREEN_BASE + off), sc, width);
  bs_vdc_write_bytes((uint16_t)(g_vdc_attr_base + off), at, width);
}

static void vdc_draw_box_border(uint8_t row, uint8_t col0, uint8_t width,
                                const char *title, uint8_t fg, uint8_t flags) {
  uint8_t sc[28];
  uint8_t at[28];
  uint8_t i;
  uint16_t off = (uint16_t)row * VDC_COLS + col0;
  if (width > 28u) {
    width = 28u;
  }
  for (i = 0u; i < width; ++i) {
    uint8_t attr = 0u;
    uint8_t ch = (i == 0u || i + 1u == width) ? (uint8_t)'+' : (uint8_t)'-';
    sc[i] = bs_vdc_encode_text_cell(ch, fg, flags, &attr);
    at[i] = attr;
  }
  if (title != NULL) {
    uint8_t tlen = (uint8_t)strlen(title);
    uint8_t start = (tlen + 2u < width) ? (uint8_t)((width - tlen) >> 1) : 1u;
    for (i = 0u; i < tlen && (uint8_t)(start + i + 1u) < width; ++i) {
      uint8_t attr = 0u;
      sc[start + i] = bs_vdc_encode_text_cell((uint8_t)title[i], BS_COLOR_WHITE, flags, &attr);
      at[start + i] = attr;
    }
  }
  bs_vdc_write_bytes((uint16_t)(VDC_SCREEN_BASE + off), sc, width);
  bs_vdc_write_bytes((uint16_t)(g_vdc_attr_base + off), at, width);
}

uint8_t bs_ui_show_context_menu(const bs_tab_manager_t *mgr,
                                bs_mouse_state_t *mouse) {
  static const char *const kItems[CTX_ITEMS] = {
      "Back", "Forward", "Reload", "DHCP / Setup", "New Web Tab",
      "Open BBS Dir", "about:cache", "SID Music", "Mute SID", "Close Tab"};
  const uint8_t box_col = 27u;
  const uint8_t box_w = 24u;
  uint8_t sel = 0u;
  uint8_t dirty = 1u;
  (void)mgr;

  for (;;) {
    uint8_t raw_key;
    if (dirty) {
      uint8_t i;
      vdc_draw_box_border(5u, box_col, box_w, " Menu ", BS_COLOR_CYAN,
                          BS_VDC_ATTR_REVERSE);
      for (i = 0u; i < CTX_ITEMS; ++i) {
        vdc_draw_box_slice((uint8_t)(6u + i), box_col, box_w, kItems[i],
                           (i == sel) ? BS_COLOR_YELLOW : BS_COLOR_WHITE,
                           (i == sel) ? BS_VDC_ATTR_REVERSE : 0u,
                           BS_COLOR_CYAN);
      }
      vdc_draw_box_border((uint8_t)(6u + CTX_ITEMS), box_col, box_w, NULL,
                          BS_COLOR_CYAN, 0u);
      dirty = 0u;
    }
    bs_asm_wait_vblank();
    bs_sid_tick();
    bs_mouse_hw_poll(mouse);
    if (mouse != NULL && mouse->left_clicked) {
      uint8_t mcol = (uint8_t)(mouse->x >> 2);
      uint8_t mrow = (uint8_t)(mouse->y >> 3);
      if (mcol >= box_col && mcol < (uint8_t)(box_col + box_w) &&
          mrow >= 6u && mrow < (uint8_t)(6u + CTX_ITEMS)) {
        return (uint8_t)(mrow - 6u);
      }
      return 0xFFu;
    }
    if (mouse != NULL && mouse->right_clicked) {
      return 0xFFu;
    }
    raw_key = poll_key(mouse);
    if (raw_key != 0u) {
      uint8_t ak = bs_petscii_to_ascii(raw_key);
      if (raw_key == BS_KEY_CURS_DOWN || ak == 'j') {
        sel = (sel + 1u >= CTX_ITEMS) ? 0u : (uint8_t)(sel + 1u);
        dirty = 1u;
      } else if (raw_key == BS_KEY_CURS_UP || ak == 'k') {
        sel = (sel == 0u) ? (uint8_t)(CTX_ITEMS - 1u) : (uint8_t)(sel - 1u);
        dirty = 1u;
      } else if (raw_key == BS_KEY_ENTER) {
        return sel;
      } else if (raw_key == BS_KEY_STOP || raw_key == BS_KEY_ESC) {
        return 0xFFu;
      }
    }
  }
}

uint8_t bs_ui_edit_address_bar(bs_tab_manager_t *mgr,
                               bs_mouse_state_t *mouse) {
  uint8_t dirty = 1u;
  uint8_t start = 0u;

  bs_edit_start_addr(bs_tabs_at(mgr, mgr->active_index)->url);

  for (;;) {
    uint8_t act;
    if (dirty) {
      uint8_t i, lo, hi, has_s;
      if (g_ed.cursor < start) {
        start = g_ed.cursor;
      } else if (g_ed.cursor > (uint8_t)(start + 70u)) {
        start = (uint8_t)(g_ed.cursor - 70u);
      }
      has_s = (uint8_t)(g_ed.anchor != g_ed.cursor);
      bs_edit_sel_range_g(&lo, &hi);
      vdc_row_fill(BS_COLOR_BLUE, BS_VDC_ATTR_REVERSE);
      vdc_row_put(0u, "[GO>]", BS_COLOR_YELLOW, BS_VDC_ATTR_REVERSE, 5u);
      for (i = 0u; i < 71u; ++i) {
        uint8_t idx = (uint8_t)(start + i);
        char ch = (idx < g_ed.len) ? g_addr_buf[idx] : ' ';
        uint8_t in_s = (has_s && idx >= lo && idx < hi) ? 1u : 0u;
        uint8_t is_c = (!has_s && idx == g_ed.cursor) ? 1u : 0u;
        uint8_t attr = 0u;
        uint8_t fg = in_s ? BS_COLOR_CYAN : (is_c ? BS_COLOR_YELLOW : BS_COLOR_WHITE);
        uint8_t fl = in_s ? 0u : (is_c ? BS_VDC_ATTR_BLINK : BS_VDC_ATTR_REVERSE);
        g_row_sc[6u + i] = bs_vdc_encode_text_cell((uint8_t)(is_c && idx >= g_ed.len ? '_' : ch),
                                                   fg, fl, &attr);
        g_row_at[6u + i] = attr;
      }
      vdc_flush_row(1u);
      dirty = 0u;
    }
    bs_asm_wait_vblank();
    bs_sid_tick();
    bs_mouse_hw_poll(mouse);
    act = bs_edit_poll_step(poll_key(mouse), 1u, start);
    if (act == 1u) {
      dirty = 1u;
    } else if (act == 2u) {
      if (bs_addr_commit_url(mgr, g_addr_buf)) {
        bs_sid_play(BS_SFX_UI_CLICK);
        return 1u;
      }
      bs_sid_play(BS_SFX_ERROR);
    } else if (act == 3u) {
      render_address_bar(mgr);
      return 0u;
    }
  }
}
