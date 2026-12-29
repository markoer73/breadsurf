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

#include "breadsurf/c64_ui.h"

#include "breadsurf/bbs_phonebook.h"
#include "breadsurf/bs_clip.h"
#include "breadsurf/cookies.h"
#include "breadsurf/c64_hw.h"
#include "breadsurf/extmem.h"
#include "breadsurf/net_ip.h"
#include "breadsurf/page_cache.h"
#include "breadsurf/sid_sfx.h"
#include "breadsurf/style_palette.h"
#include "breadsurf/url.h"

#include <stddef.h>
#include <string.h>

#define BS_SCREEN_RAM ((uint8_t *)0x0400u)
#define BS_COLOR_RAM  ((uint8_t *)0xD800u)

#define CTX_W 18u
#define CTX_ITEMS 10u
#define CTX_H (CTX_ITEMS + 2u)

static uint8_t g_pen_col;
static uint8_t g_pen_rev;
static uint8_t g_pen_max;

static char g_line[41];
extern bs_url_t g_shared_url;
#define g_addr_parsed g_shared_url
static uint8_t g_ui_net_mode = 0u;
static uint8_t g_ui_has_rtc = 0u;
static uint16_t g_ui_t1_sec = 0u;

void bs_ui_set_net_meta(uint8_t net_mode, uint8_t has_rtc, uint32_t t1_sec) {
  g_ui_net_mode = net_mode;
  g_ui_has_rtc = has_rtc;
  g_ui_t1_sec = (uint16_t)t1_sec;
}

#if defined(__clang__) && !defined(BREADSURF_HOST_TEST)
#define BS_UI_NOINLINE __attribute__((noinline))
#else
#define BS_UI_NOINLINE
#endif

static BS_UI_NOINLINE uint16_t row_off(uint8_t y) {
  return (uint16_t)(((uint16_t)y << 5) + ((uint16_t)y << 3));
}

void bs_ui_lock_charset(void) {
  *(volatile uint8_t *)0x0291u = 0x80u;
  *(volatile uint8_t *)0xD018u = 0x17u;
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

static BS_UI_NOINLINE void append_str(char *dst, uint8_t max_len, const char *src) {
  uint8_t dlen = (uint8_t)strlen(dst);
  uint8_t i = 0u;
  while (src[i] != '\0' && (uint8_t)(dlen + 1u) < max_len) {
    dst[dlen++] = src[i++];
  }
  dst[dlen] = '\0';
}

BS_UI_NOINLINE void bs_ui_append_u16(char *dst, uint8_t max_len, uint16_t val) {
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

static BS_UI_NOINLINE void line_add(const char *src) {
  append_str(g_line, 40u, src);
}

static BS_UI_NOINLINE void line_set(const char *src) {
  g_line[0] = '\0';
  append_str(g_line, 40u, src);
}

static BS_UI_NOINLINE void line_u16(uint16_t val) {
  bs_ui_append_u16(g_line, 40u, val);
}

static BS_UI_NOINLINE void line_ipv4(const uint8_t ip[4]) {
  uint8_t i;
  for (i = 0u; i < 4u; ++i) {
    if (i > 0u) {
      line_add(".");
    }
    line_u16((uint16_t)ip[i]);
  }
}

static BS_UI_NOINLINE void ui_frame_tick(void) {
  bs_asm_wait_vblank();
  bs_ui_lock_charset();
  bs_sid_tick();
}

/* Convert standard ASCII (llvm-mos) to C64 $D018=$17 lowercase/uppercase screen code. */
static BS_UI_NOINLINE uint8_t char_to_scr(char c) {
  uint8_t ch = (uint8_t)c;
  if (ch >= 0x61u && ch <= 0x7Au) {
    return (uint8_t)(ch - 0x60u); /* a..z -> $01..$1A */
  }
  if (ch >= 0x41u && ch <= 0x5Au) {
    return ch;                    /* A..Z -> $41..$5A */
  }
  if (ch >= 0x20u && ch <= 0x3Fu) {
    return ch;                    /* space, punctuation, 0..9 */
  }
  if (ch == 0x40u) {
    return 0x00u;                 /* '@' */
  }
  if (ch >= 0x5Bu && ch <= 0x5Eu) {
    return (uint8_t)(ch - 0x40u); /* [ \ ] ^ */
  }
  if (ch == 0x5Fu) {
    return 0x64u;                 /* '_' */
  }
  if (ch == 0x7Cu) {
    return 0x5Du;                 /* '|' vertical bar */
  }
  return 0x20u;
}

static BS_UI_NOINLINE void draw_at(uint8_t x, uint8_t y, const char *s) {
  uint16_t off = (uint16_t)(row_off(y) + x);
  uint8_t i = 0u;
  uint8_t rev = g_pen_rev ? 0x80u : 0x00u;
  while (s[i] != '\0' && i < g_pen_max && (uint8_t)(x + i) < 40u) {
    BS_SCREEN_RAM[off + i] = (uint8_t)(char_to_scr(s[i]) | rev);
    BS_COLOR_RAM[off + i] = g_pen_col;
    ++i;
  }
}

static BS_UI_NOINLINE void draw_line2(uint8_t y, uint8_t col) {
  g_pen_col = col;
  draw_at(2u, y, g_line);
}

static BS_UI_NOINLINE void fill_row(uint8_t y, uint8_t color, uint8_t ch) {
  uint16_t off = row_off(y);
  bs_asm_fill_row(BS_SCREEN_RAM + off, BS_COLOR_RAM + off, ch, color);
}

static BS_UI_NOINLINE void draw_tab_hdr(const char *title) {
  g_pen_col = BS_COLOR_YELLOW;
  draw_at(1u, 3u, title);
  fill_row(4u, BS_COLOR_GRAY2, 0x2Du);
}

void bs_ui_init(void) {
  *(volatile uint8_t *)0xD020u = BS_COLOR_BLUE;
  *(volatile uint8_t *)0xD021u = BS_COLOR_BLACK;
  bs_asm_clear_screen();
  bs_ui_lock_charset();
}

void bs_ui_shutdown_video(void) {
}

void bs_ui_status_banner(const char *msg) {
  bs_ui_lock_charset();
  fill_row(2u, BS_COLOR_BLUE, 0xA0u);
  g_pen_col = BS_COLOR_YELLOW;
  g_pen_rev = 1u;
  g_pen_max = 38u;
  draw_at(1u, 2u, msg);
}

static void render_tab_bar(const bs_tab_manager_t *mgr) {
  uint8_t i;
  uint8_t x = 0u;
  uint8_t k;
  const bs_tab_t *t = mgr->tabs;

  fill_row(0u, BS_COLOR_BLUE, 0xA0u);
  g_pen_rev = 1u;
  g_pen_max = 8u;
  for (i = 0u; i < BS_MAX_TABS_HARD && x < 34u; ++i, ++t) {
    if (t->in_use) {
      g_pen_col = (i == mgr->active_index) ? BS_COLOR_LIGHTBLUE : BS_COLOR_GRAY1;
      g_line[0] = (char)('1' + i);
      g_line[1] = ':';
      k = 2u;
      if (t->unread) {
        g_line[k++] = '*';
      }
      g_line[k] = '\0';
      append_str(g_line, 9u, t->title);
      draw_at(x, 0u, g_line);
      x = (uint8_t)(x + 9u);
    }
  }
  g_pen_col = BS_COLOR_GREEN;
  g_pen_max = 3u;
  draw_at(36u, 0u, "[+]");
}

static BS_UI_NOINLINE void render_address_bar(const bs_tab_manager_t *mgr) {
  static const char *const kBadges[6] = {
      "[URL]", "[BBS]", "[GPH]", "[FTP]", "[TLS]", "[INT]"
  };
  static const uint8_t kBadgeCols[6] = {
      BS_COLOR_CYAN, BS_COLOR_YELLOW, BS_COLOR_LIGHTBLUE,
      BS_COLOR_ORANGE, BS_COLOR_LIGHTGREEN, BS_COLOR_ORANGE
  };
  const bs_tab_t *t = bs_tabs_at(mgr, mgr->active_index);
  uint8_t bi = 0u;
  if (t->interrupted) {
    bi = 5u;
  } else if (t->kind >= BS_TAB_BBS && t->kind <= BS_TAB_FTP) {
    bi = (uint8_t)t->kind;
  } else if (t->upstream_https) {
    bi = 4u;
  }
  fill_row(1u, BS_COLOR_GRAY1, 0xA0u);
  g_pen_rev = 1u;
  g_pen_col = kBadgeCols[bi];
  g_pen_max = 5u;
  draw_at(0u, 1u, kBadges[bi]);
  g_pen_col = BS_COLOR_WHITE;
  g_pen_max = mgr->loading ? 27u : 33u;
  draw_at(6u, 1u, t->url);
  if (mgr->loading) {
    g_pen_col = BS_COLOR_RED;
    g_pen_max = 6u;
    draw_at(34u, 1u, "[STOP]");
  }
}

static BS_UI_NOINLINE void set_style_pen(uint8_t bg, uint8_t base_fg,
                                         uint8_t sty) {
  g_pen_col = bs_style_resolve_fg(bg, base_fg, sty);
  g_pen_rev = (sty & BS_STY_F_MARK) ? 0x80u : 0x00u;
}

static void render_doc_lines(const bs_tab_t *t, const bs_page_doc_t *doc,
                             uint8_t page_bg) {
  uint8_t row;
  uint16_t start = t->scroll_row;
  for (row = 0u; row < 22u; ++row) {
    uint16_t idx = start + row;
    uint16_t off;
    uint8_t base_fg;
    uint8_t k;
    uint8_t sty = 0u;
    uint8_t col = 0u;
    const char *s;
    if (idx >= doc->line_count) {
      break;
    }
    base_fg = (uint8_t)(doc->line_colors[idx] & 0x0Fu);
    if (page_bg != BS_COLOR_BLACK) {
      if (base_fg == BS_COLOR_WHITE) {
        base_fg = bs_style_theme_body(page_bg);
      } else if (base_fg == BS_COLOR_YELLOW) {
        base_fg = bs_style_theme_heading(page_bg);
      }
    }
    for (k = 0u; k < doc->link_count; ++k) {
      if (doc->links[k].line == idx) {
        base_fg = bs_visited_check(doc->links[k].href)
                      ? bs_style_theme_visited(page_bg)
                      : bs_style_theme_link(page_bg);
        break;
      }
    }
    set_style_pen(page_bg, base_fg, 0u);
    off = (uint16_t)(row_off((uint8_t)(2u + row)) + 1u);
    s = doc->lines[idx];
    {
      uint8_t s0 = 1u, s1 = 0u;
      (void)bs_psel_row_bounds((uint8_t)idx, &s0, &s1);
      while (*s != '\0' && col < 38u) {
        uint8_t ch = (uint8_t)(*s++);
        if (ch < 0x20u) {
          sty = bs_style_apply_ctrl(sty, ch);
          set_style_pen(page_bg, base_fg, sty);
          continue;
        }
        {
          uint8_t sel = (col >= s0 && col <= s1) ? 1u : 0u;
          BS_SCREEN_RAM[off + col] = (uint8_t)(char_to_scr((char)ch) | (g_pen_rev ^ (sel ? 0x80u : 0x00u)));
          BS_COLOR_RAM[off + col] = sel ? BS_COLOR_CYAN : g_pen_col;
        }
        ++col;
      }
    }
  }
}

static void render_viewport(const bs_tab_manager_t *mgr,
                            const bs_page_doc_t *doc,
                            uint8_t doc_tab_index) {
  const bs_tab_t *t = bs_tabs_at(mgr, mgr->active_index);
  const bs_extmem_info_t *ext = bs_extmem_info();
  uint8_t is_web_doc = (uint8_t)(
      doc != NULL && doc->loaded && doc_tab_index == mgr->active_index &&
      (t->kind == BS_TAB_WEB ||
       (t->kind == BS_TAB_BBS && strcmp(t->url, "about:bbs") != 0)));
  uint8_t page_bg = is_web_doc ? (uint8_t)(doc->page_bg & 0x0Fu) : BS_COLOR_BLACK;
  uint8_t y;

  *(volatile uint8_t *)0xD021u = page_bg;
  for (y = 2u; y < 24u; ++y) {
    fill_row(y, page_bg, 0x20u);
  }

  if (is_web_doc) {
    render_doc_lines(t, doc, page_bg);
    return;
  }

  g_pen_rev = 0u;
  g_pen_max = 38u;

  if (t->kind == BS_TAB_BBS) {
    uint8_t i;
    uint8_t cnt = bs_bbs_count();
    draw_tab_hdr("BreadSurf 64 - BBS Dir");
    g_pen_col = BS_COLOR_LIGHTBLUE;
    for (i = 0u; i < cnt && i < 14u; ++i) {
      const bs_bbs_entry_t *e = bs_bbs_get(i);
      uint8_t slen;
      g_line[0] = '\0';
      line_u16((uint16_t)(i + 1u));
      line_add(". ");
      line_add(e->name);
      slen = (uint8_t)strlen(g_line);
      while (slen < 18u) {
        g_line[slen++] = ' ';
      }
      g_line[slen] = '\0';
      line_add(e->petscii ? "PET " : "ANS ");
      line_u16((uint16_t)e->cols);
      line_add("c :");
      line_u16(e->port);
      draw_at(1u, (uint8_t)(6u + i), g_line);
    }
    g_pen_col = BS_COLOR_GRAY3;
    draw_at(1u, 22u, "Click BBS to connect");
  } else if (t->kind == BS_TAB_ABOUT) {
    static const char *const kExtNames[3] = {"Stock 64K", "REU", "GeoRAM"};
    static const char *const kNicNames[4] = {"None", "RR-Net", "TFE", "SwiftLink SLIP"};
    static const char *const kClkNames[3] = {" (Jiffy)", " (RTC)", " (NTP)"};
    uint8_t et = (ext->type <= 2u) ? (uint8_t)ext->type : 0u;
    uint8_t nt = (uint8_t)bs_net_nic_type();
    if (nt > 3u) { nt = 0u; }
    draw_tab_hdr("BreadSurf 64 - Cache");
    line_set("RAM: ");
    line_add(kExtNames[et]);
    line_add(" (");
    line_u16(ext->size_kb);
    line_add(" KB)");
    draw_line2(6u, BS_COLOR_LIGHTGREEN);
    line_set("NIC: ");
    line_add(kNicNames[nt]);
    draw_line2(8u, BS_COLOR_WHITE);
    line_set("Tabs: ");
    line_u16((uint16_t)mgr->tab_count);
    line_add("/");
    line_u16((uint16_t)mgr->max_tabs);
    line_add(" Sl:");
    line_u16(ext->slot_count);
    draw_line2(10u, BS_COLOR_CYAN);
    line_set("Cache: ");
    line_u16((uint16_t)bs_cache_entry_count());
    line_add(" pg  Hits: ");
    line_u16(bs_cache_hit_count());
    line_add("  Ck:");
    {
      extern uint8_t g_cookies_ovl_ready;
      if (g_cookies_ovl_ready) {
        line_u16((uint16_t)bs_cookie_count());
      } else {
        line_add("REU");
      }
    }
    draw_line2(12u, BS_COLOR_LIGHTBLUE);
    {
      const bs_net_cfg_t *ncfg = bs_net_config_ptr();
      line_set("Mode: ");
      line_add(g_ui_net_mode ? "STATIC" : "DHCP");
      line_add(kClkNames[g_ui_has_rtc <= 2u ? g_ui_has_rtc : 0u]);
      draw_line2(14u, BS_COLOR_GRAY3);
      line_set("IP: ");
      line_ipv4(ncfg->ip);
      line_add("  DNS: ");
      line_ipv4(ncfg->dns);
      draw_line2(16u, BS_COLOR_GRAY3);
      line_set("GW: ");
      line_ipv4(ncfg->gateway);
      if (ncfg->proxy_port != 0u) {
        line_add(" P:");
        line_u16(ncfg->proxy_port);
      } else if (g_ui_t1_sec > 0u) {
        line_add(" T1:");
        line_u16(g_ui_t1_sec);
        line_add("s");
      }
      draw_line2(18u, BS_COLOR_GRAY3);
      draw_at(2u, 20u, "[D] DHCP  UA: BreadSurf");
    }
  } else {
    static const struct {
      uint8_t x;
      uint8_t y;
      uint8_t col;
      const char *txt;
    } kWelcome[8] = {
        {1u, 3u, BS_COLOR_YELLOW, "BreadSurf 64 v0.3"},
        {2u, 6u, BS_COLOR_WHITE, "Key/click (L=URL W=80c):"},
        {3u, 8u, BS_COLOR_LIGHTGREEN, "[1-4] Tabs  [+] New"},
        {3u, 10u, BS_COLOR_CYAN, "[B] BBS     [C] Cache"},
        {3u, 12u, BS_COLOR_LIGHTBLUE, "[F7] Menu   [M] SID"},
        {3u, 14u, BS_COLOR_GRAY3, "[X] Close   [Q] Quit"},
        {2u, 19u, BS_COLOR_YELLOW, "[R] Reload [U] Mus [D] DHCP"},
        {2u, 21u, BS_COLOR_GRAY2, "Up/Dn Scroll | R-Click"}
    };
    uint8_t wi;
    fill_row(4u, BS_COLOR_LIGHTBLUE, 0x2Du);
    for (wi = 0u; wi < 8u; ++wi) {
      g_pen_col = kWelcome[wi].col;
      draw_at(kWelcome[wi].x, kWelcome[wi].y, kWelcome[wi].txt);
    }
    g_pen_col = BS_COLOR_WHITE;
    line_set("URL: ");
    line_add(t->url);
    draw_at(2u, 17u, g_line);
  }
}

static void render_status_bar(const bs_tab_manager_t *mgr) {
  static const char *const kExtTags[3] = {"64K", "REU", "GEO"};
  static const char *const kNicTags[4] = {"OFF", "RRN", "TFE", "SLP"};
  const bs_extmem_info_t *ext = bs_extmem_info();
  uint8_t et = (ext->type <= 2u) ? (uint8_t)ext->type : 0u;
  uint8_t nt = (uint8_t)bs_net_nic_type();
  if (nt > 3u) { nt = 0u; }

  fill_row(24u, BS_COLOR_BLUE, 0xA0u);
  line_set(" ");
  line_add(kExtTags[et]);
  line_add(":");
  line_u16(ext->size_kb);
  line_add("K | ");
  line_add(kNicTags[nt]);
  line_add(" | T:");
  line_u16((uint16_t)mgr->tab_count);
  line_add("/");
  line_u16((uint16_t)mgr->max_tabs);
  line_add(" | SID:");
  line_add(bs_sid_is_muted()
               ? "OFF"
               : (bs_sid_music_is_playing() ? "MUS" : "ON"));
  g_pen_col = BS_COLOR_WHITE;
  g_pen_rev = 1u;
  g_pen_max = 40u;
  draw_at(0u, 24u, g_line);
}

BS_UI_NOINLINE void bs_ui_render(const bs_tab_manager_t *mgr, const bs_page_doc_t *doc,
                  uint8_t doc_tab_index) {
  bs_ui_lock_charset();
  render_tab_bar(mgr);
  render_address_bar(mgr);
  render_viewport(mgr, doc, doc_tab_index);
  render_status_bar(mgr);
}

uint8_t bs_ui_show_context_menu(const bs_tab_manager_t *mgr,
                                bs_mouse_state_t *mouse) {
  static const char *const kItems[CTX_ITEMS] = {
      " Back       [<] ",
      " Forward    [>] ",
      " Reload     [R] ",
      " Renew DHCP [D] ",
      " New Web Tab    ",
      " Open BBS Dir   ",
      " about:cache    ",
      " SID Music  [U] ",
      " Mute SID   [M] ",
      " Close Tab  [X] "
  };
  uint8_t x0 = 10u;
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

  if (mouse != NULL) {
    uint8_t mcol = (uint8_t)(mouse->x >> 3);
    uint8_t mrow = (uint8_t)(mouse->y >> 3);
    x0 = (mcol > (uint8_t)(40u - CTX_W)) ? (uint8_t)(40u - CTX_W) : mcol;
    if (mrow < 2u) {
      y0 = 2u;
    } else if (mrow > (uint8_t)(24u - CTX_H)) {
      y0 = (uint8_t)(24u - CTX_H);
    } else {
      y0 = mrow;
    }
  }

  g_pen_rev = 1u;
  g_pen_col = BS_COLOR_WHITE;
  g_pen_max = CTX_W;
  draw_at(x0, y0, "+----------------+");
  for (r = 0u; r < CTX_ITEMS; ++r) {
    uint8_t ry = (uint8_t)(y0 + 1u + r);
    uint16_t ro = (uint16_t)(row_off(ry) + x0);
    BS_SCREEN_RAM[ro] = 0xDDu;
    BS_SCREEN_RAM[ro + 17u] = 0xDDu;
    BS_COLOR_RAM[ro] = BS_COLOR_WHITE;
    BS_COLOR_RAM[ro + 17u] = BS_COLOR_WHITE;
    g_pen_col = BS_COLOR_GRAY3;
    g_pen_max = 16u;
    draw_at((uint8_t)(x0 + 1u), ry, kItems[r]);
  }
  g_pen_max = CTX_W;
  draw_at(x0, (uint8_t)(y0 + CTX_ITEMS + 1u), "+----------------+");

  for (;;) {
    if (sel != prev_sel) {
      for (r = 0u; r < CTX_ITEMS; ++r) {
        uint8_t disabled = (uint8_t)((r == 0u && !can_back) || (r == 1u && !can_fwd));
        uint8_t col = (r == sel) ? BS_COLOR_LIGHTBLUE
                                 : (disabled ? BS_COLOR_GRAY1 : BS_COLOR_GRAY3);
        uint16_t base = (uint16_t)(row_off((uint8_t)(y0 + 1u + r)) + x0 + 1u);
        memset(BS_COLOR_RAM + base, col, 16u);
      }
      prev_sel = sel;
    }

    ui_frame_tick();

    if (mouse != NULL) {
      uint8_t mcol;
      uint8_t mrow;
      bs_mouse_hw_poll(mouse);
      mcol = (uint8_t)(mouse->x >> 3);
      mrow = (uint8_t)(mouse->y >> 3);
      if (mcol > x0 && mcol < (uint8_t)(x0 + CTX_W - 1u) &&
          mrow >= (uint8_t)(y0 + 1u) && mrow < (uint8_t)(y0 + 1u + CTX_ITEMS)) {
        sel = (uint8_t)(mrow - (y0 + 1u));
        if (mouse->left_clicked) {
          result = sel;
          break;
        }
      } else if (mouse->left_clicked || mouse->right_clicked) {
        result = 0xFFu;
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

  return result;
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
      } else if (g_ed.cursor > (uint8_t)(start + 32u)) {
        start = (uint8_t)(g_ed.cursor - 32u);
      }
      has_s = (uint8_t)(g_ed.anchor != g_ed.cursor);
      bs_edit_sel_range_g(&lo, &hi);
      fill_row(1u, BS_COLOR_BLUE, 0xA0u);
      g_pen_rev = 1u;
      g_pen_col = BS_COLOR_YELLOW;
      g_pen_max = 5u;
      draw_at(0u, 1u, "[GO>]");
      for (i = 0u; i < 33u; ++i) {
        uint8_t idx = (uint8_t)(start + i);
        uint8_t ch = (idx < g_ed.len) ? (uint8_t)g_addr_buf[idx] : ' ';
        uint8_t in_s = (has_s && idx >= lo && idx < hi) ? 1u : 0u;
        uint8_t is_c = (!has_s && idx == g_ed.cursor) ? 1u : 0u;
        uint16_t cell = (uint16_t)(46u + i);
        BS_SCREEN_RAM[cell] = (uint8_t)(char_to_scr((char)ch) | ((in_s || is_c) ? 0x00u : 0x80u));
        BS_COLOR_RAM[cell] = in_s ? BS_COLOR_CYAN : (is_c ? BS_COLOR_YELLOW : BS_COLOR_WHITE);
      }
      dirty = 0u;
    }
    ui_frame_tick();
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
