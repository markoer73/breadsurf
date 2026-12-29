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

#include "breadsurf/bbs_phonebook.h"
#include "breadsurf/bs_cfg.h"
#include "breadsurf/bs_clip.h"
#include "breadsurf/bs_hw_stage.h"
#include "breadsurf/c64_hw.h"
#include "breadsurf/c64_ui.h"
#include "breadsurf/cookies.h"
#include "breadsurf/extmem.h"
#include "breadsurf/mouse.h"
#include "breadsurf/net_ip.h"
#include "breadsurf/ntp_client.h"
#include "breadsurf/overlay_mgr.h"
#include "breadsurf/page_cache.h"
#include "breadsurf/sid_sfx.h"
#include "breadsurf/tabs.h"
#include "breadsurf/url.h"
#include "breadsurf/web_client.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

extern bs_tab_manager_t g_tabs;
#if defined(BREADSURF_80COL) && !defined(BREADSURF_HOST_TEST)
typedef char bs_fetch_fits_05e3[(sizeof(bs_fetch_t) <= 0x0Eu) ? 1 : -1];
typedef char bs_mouse_fits_05f1[(sizeof(bs_mouse_state_t) <= 0x0Fu) ? 1 : -1];
extern bs_mouse_state_t g_mouse;
extern bs_fetch_t g_fetch;
#else
bs_mouse_state_t g_mouse;
bs_fetch_t g_fetch;
#endif
bs_page_doc_t g_doc;
static uint8_t g_doc_tab = 0xFFu;
#ifndef BREADSURF_NO_TELNET
static uint8_t g_telnet_active = 0u;
static bs_telnet_filter_t g_telnet_filter;
static uint8_t g_telnet_petscii = 0u;
static uint8_t g_tx_tmp[64];
static uint8_t g_iac_reply[32];
#endif
extern bs_url_t g_shared_url;
static uint8_t g_boot_dev;
static uint8_t g_net_mode;
static uint8_t g_dhcp_on_boot;
static uint8_t g_has_rtc;
static uint8_t g_vbl_hz;
static uint8_t g_vbl_cnt;
static uint16_t g_t1_rem_sec;
#if !defined(BREADSURF_80COL) && !defined(BREADSURF_HOST_TEST)
extern bs_ntp_stage_t g_ntp_st;
#define g_lease_start_epoch g_ntp_st.now_epoch
#else
static uint32_t g_lease_start_epoch = 0u;
#endif
static uint8_t g_dl_active = 0u;
static uint32_t g_dl_offset = 0u;
#ifdef BREADSURF_VDC
#include "breadsurf/c128_vdc.h"
static uint8_t g_vdc_img_view_active = 0u;
static uint8_t g_vdc_interlace_on = 0u;
#endif
#ifdef BREADSURF_80COL
static uint8_t g_img_view_active = 0u;
static uint8_t g_img_koala_mode = 1u;
#endif

typedef char bs_cfg_fits_doc[(sizeof(bs_page_doc_t) >= sizeof(bs_cfg_t) + 12u) ? 1 : -1];
typedef char bs_cookie_dat_fits_doc[(sizeof(bs_page_doc_t) >= BS_COOKIE_DAT16_BYTES) ? 1 : -1];

#ifndef BREADSURF_HOST_TEST
extern uint8_t g_cookies_ovl_ready;
#endif

#ifdef BREADSURF_VDC
/* Low-RAM staging buffer below $C900 soft stack (2,304 B holds 2,060 B Tier-1
 * COOKIES.DAT + BREADSURF.CFG, matching breadsurf128.ld $0801-$BFFF ceiling). */
#define BS_CFG_STAGE_ADDR  ((uint8_t *)0xC100u)
#define BS_CFG_STAGE_BYTES 2304u
#define BS_COOKIE_STAGE_ADDR  BS_CFG_STAGE_ADDR
#define BS_COOKIE_STAGE_BYTES BS_CFG_STAGE_BYTES
#elif defined(BREADSURF_KERNAL_BANKED)
/* Low-RAM staging buffer below $CA00 soft stack (visible to KERNAL LOAD/SAVE;
 * 2,304 B at $C100-$C9FF holds Tier-1 COOKIES.DAT, BREADSURF.CFG & CSS/JS stage). */
#define BS_CFG_STAGE_ADDR  ((uint8_t *)0xC100u)
#define BS_CFG_STAGE_BYTES 2304u
#define BS_COOKIE_STAGE_ADDR  BS_CFG_STAGE_ADDR
#define BS_COOKIE_STAGE_BYTES BS_CFG_STAGE_BYTES
#else
/* 80-col: g_doc is free after tabs are restored and holds a full COOKIES.DAT. */
#define BS_COOKIE_STAGE_ADDR  ((uint8_t *)&g_doc)
#define BS_COOKIE_STAGE_BYTES ((uint16_t)sizeof(g_doc))
#endif

#if defined(__clang__) && !defined(BREADSURF_HOST_TEST)
#define BS_MAIN_NOINLINE __attribute__((noinline))
#else
#define BS_MAIN_NOINLINE
#endif

#ifndef BREADSURF_80COL
uint8_t g_hw_ovl_ready; /* bit 0=CSS.OVL, bit 1=JS.OVL, bit 2=NTP.OVL in REU */
#endif

static BS_MAIN_NOINLINE void doc_line(const char *s, uint8_t col) {
  bs_doc_append_line(&g_doc, s, col);
}

static BS_MAIN_NOINLINE void show_offline_help(const char *err, const char *target_url) {
  bs_doc_clear(&g_doc);
  g_doc.loaded = 1u;
  g_doc_tab = g_tabs.active_index;
  doc_line(err, BS_COLOR_YELLOW);
  doc_line(target_url, BS_COLOR_WHITE);
  doc_line("", BS_COLOR_WHITE);
  if (bs_net_nic_type() == BS_NIC_NONE) {
    doc_line("No NIC (RR-Net/TFE/SLIP).", BS_COLOR_CYAN);
  } else {
    doc_line("[R] Retry [L] URL [D] DHCP", BS_COLOR_CYAN);
  }
  bs_sid_play(BS_SFX_ERROR);
}

static BS_MAIN_NOINLINE void save_active_doc_to_cache(void) {
  if (g_doc.loaded && g_doc_tab < BS_MAX_TABS_HARD) {
    const bs_tab_t *t = bs_tabs_at(&g_tabs, g_doc_tab);
    if (t->in_use && t->kind == BS_TAB_WEB) {
      (void)bs_cache_store(t->extmem_slot, g_doc_tab, t->hist_pos, t->url,
                           t->scroll_row, &g_doc);
    }
  }
}

static BS_MAIN_NOINLINE bs_tab_t *active_tab(void) {
  return bs_tabs_at(&g_tabs, g_tabs.active_index);
}

static BS_MAIN_NOINLINE uint8_t restore_active_doc_from_cache(void) {
  bs_tab_t *t = active_tab();
  uint16_t saved_scroll = 0u;
  if (t->kind == BS_TAB_WEB &&
      bs_cache_load(t->extmem_slot, g_tabs.active_index, t->hist_pos, t->url,
                    &saved_scroll, &g_doc)) {
    g_doc_tab = g_tabs.active_index;
    t->upstream_https = g_doc.is_https;
    if (g_doc.title[0] != '\0') {
      strncpy(t->title, g_doc.title, BS_TAB_TITLE_MAX);
      t->title[BS_TAB_TITLE_MAX] = '\0';
    }
    t->scroll_row = saved_scroll;
    return 1u;
  }
  return 0u;
}

static BS_MAIN_NOINLINE void cancel_active_fetch(uint8_t show_interrupted) {
  uint8_t ftab;
  if (g_fetch.state == BS_FETCH_IDLE) {
    return;
  }
  ftab = g_fetch.tab_index;
  if (show_interrupted && ftab < BS_MAX_TABS_HARD) {
    bs_tab_t *t = bs_tabs_at(&g_tabs, ftab);
    bs_fetch_cancel(&g_fetch, &g_doc, t->url);
    t->interrupted = 1u;
    g_doc_tab = ftab;
    t->scroll_row = 0u;
    bs_sid_play(BS_SFX_UI_CLICK);
  } else {
    bs_net_op_abort();
  }
  g_fetch.state = BS_FETCH_IDLE;
  g_tabs.loading = 0u;
  g_tabs.loading_tab = 0xFFu;
  bs_mouse_hw_set_busy(&g_mouse, 0u);
}

static BS_MAIN_NOINLINE void switch_to_tab(uint8_t idx) {
  if (idx == g_tabs.active_index) {
    return;
  }
  bs_psel_clear();
  if (g_fetch.state == BS_FETCH_IDLE) {
    save_active_doc_to_cache();
  }
  if (bs_tabs_activate(&g_tabs, idx)) {
    bs_sid_play(BS_SFX_TAB_SWITCH);
    if (g_fetch.state == BS_FETCH_IDLE &&
        !restore_active_doc_from_cache() && g_doc_tab != idx) {
      /* Leave g_doc untouched for background BBS or speed dial */
    }
  }
}

static BS_MAIN_NOINLINE uint8_t save_and_chain_prg(const char *prg_name,
                                                   uint8_t name_len,
                                                   uint8_t target_cols) {
  /* Reuse g_doc as bs_cfg_t scratch and encoded blob scratch (0 extra BSS). */
  bs_cfg_t *cfg = (bs_cfg_t *)&g_doc;
  const bs_net_cfg_t *ncfg = bs_net_config_ptr();
  uint16_t clen;

  save_active_doc_to_cache();
#ifndef BREADSURF_NO_TELNET
  if (g_telnet_active) {
    bs_tcp_close();
    g_telnet_active = 0u;
  }
#endif

  bs_cfg_defaults(cfg);
  cfg->net_mode = g_net_mode;
  cfg->dhcp_on_boot = g_dhcp_on_boot;
  /* ip, netmask, gateway, dns, proxy_ip are 20 contiguous bytes in both structs. */
  memcpy(cfg->ip, ncfg->ip, 20u);
  cfg->proxy_port = ncfg->proxy_port;
  cfg->nic_base = ncfg->nic_base;
  cfg->lease_start_epoch = g_lease_start_epoch;
  cfg->lease_t1_sec = (uint32_t)g_t1_rem_sec;
  cfg->cols = target_cols;
#ifndef BREADSURF_80COL
  cfg->ntp_enabled = (g_hw_ovl_ready & 4u) ? 1u : 0u;
#endif
#ifdef BREADSURF_80COL
  cfg->scroll_mode = bs_ui_get_scroll_mode();
  cfg->horiz_scroll = bs_ui_get_horiz_scroll();
#endif
  cfg->sid_sfx = bs_sid_is_muted() ? 0u : 1u;
  cfg->sid_music = bs_sid_music_is_playing() ? 1u : 0u;
  cfg->dl_active = g_dl_active;
  cfg->dl_offset = g_dl_offset;
  bs_cfg_capture_tabs(cfg, &g_tabs);

#ifdef BREADSURF_KERNAL_BANKED
  clen = bs_cfg_encode(cfg, BS_CFG_STAGE_ADDR, BS_CFG_STAGE_BYTES);
  if (clen > 0u) {
    (void)bs_cfg_save_disk(g_boot_dev, BS_CFG_STAGE_ADDR, clen);
  }
  if (g_cookies_ovl_ready != 0u) {
    clen = bs_cookie_encode(BS_CFG_STAGE_ADDR, BS_CFG_STAGE_BYTES);
    if (clen > 0u) {
      (void)bs_cookie_save_disk(g_boot_dev, BS_CFG_STAGE_ADDR, clen);
    }
  }
#else
  clen = bs_cfg_encode(cfg, (uint8_t *)&g_doc, (uint16_t)sizeof(g_doc));
  if (clen > 0u) {
    (void)bs_cfg_save_disk(g_boot_dev, (const uint8_t *)&g_doc, clen);
  }
  if (g_cookies_ovl_ready != 0u) {
    clen = bs_cookie_encode((uint8_t *)&g_doc, (uint16_t)sizeof(g_doc));
    if (clen > 0u) {
      (void)bs_cookie_save_disk(g_boot_dev, (const uint8_t *)&g_doc, clen);
    }
  }
#endif

  bs_mouse_hw_shutdown(&g_mouse);
  bs_ui_shutdown_video();
  bs_sid_set_muted(1u);
#ifdef BREADSURF_KERNAL_BANKED
  bs_asm_kernal_bank_off();
#endif
  for (;;) {
    if (bs_asm_chain_load(prg_name, name_len, g_boot_dev) != 0u) {
      break;
    }
    if (bs_asm_chain_swap_prompt(name_len) == 0u) {
      break;
    }
  }

  /* Only reached if user canceled disk swap: restore UI & show status. */
#ifdef BREADSURF_KERNAL_BANKED
  bs_asm_kernal_bank_on();
#endif
  bs_ui_init();
  bs_mouse_hw_init(&g_mouse);
  if (g_net_mode == BS_NET_MODE_DHCP) {
    bs_sid_set_muted(0u);
  }
  show_offline_help("Canceled", "about:cache");
  return 1u;
}

static BS_MAIN_NOINLINE uint8_t save_and_chain_dhcp(void) {
#ifdef BREADSURF_VDC
  return save_and_chain_prg("DHCP", 4u, BS_COLS_VDC);
#elif defined(BREADSURF_80COL)
  return save_and_chain_prg("DHCP", 4u, 80u);
#else
  return save_and_chain_prg("DHCP", 4u, 40u);
#endif
}

static BS_MAIN_NOINLINE void navigate_active_tab(uint8_t bbs_petscii_hint) {
  bs_tab_t *t = active_tab();
  uint8_t flags = 0u;
#ifdef BREADSURF_NO_TELNET
  (void)bbs_petscii_hint;
#endif

  cancel_active_fetch(0u);
#ifndef BREADSURF_NO_TELNET
  if (g_telnet_active) {
    bs_tcp_close();
    g_telnet_active = 0u;
  }
#endif
  t->interrupted = 0u;

  if (t->kind == BS_TAB_ABOUT ||
      (t->kind == BS_TAB_BBS && strcmp(t->url, "about:bbs") == 0)) {
    g_doc_tab = 0xFFu;
    return;
  }

  if (t->kind == BS_TAB_WEB) {
    bs_visited_mark(t->url);
#ifdef BREADSURF_80COL
    {
      uint8_t ulen = (uint8_t)strlen(t->url);
      if (ulen >= 4u) {
        const char *e = t->url + ulen - 4u;
        if (e[0] == '.' && ((e[1] | 0x20u) == 'b' || (e[1] | 0x20u) == 'p')) {
          flags |= BS_FETCH_F_IMAGE;
        }
      }
      if (!(flags & BS_FETCH_F_IMAGE)) {
        const char *p = t->url;
        while (*p != '\0') {
          if (p[0] == '_' && p[1] == '_' && p[2] == 'c') {
            flags |= BS_FETCH_F_IMAGE;
            break;
          }
          ++p;
        }
      }
      if (g_img_koala_mode) {
        flags |= BS_FETCH_F_KOALA;
      }
    }
#endif
#ifdef BREADSURF_VDC
    {
      uint8_t ulen = (uint8_t)strlen(t->url);
      if (ulen >= 4u) {
        const char *e = t->url + ulen - 4u;
        if (e[0] == '.' && ((e[1] | 0x20u) == 'b' || (e[1] | 0x20u) == 'p')) {
          flags |= BS_FETCH_F_IMAGE;
        }
      }
      if (!(flags & BS_FETCH_F_IMAGE)) {
        const char *p = t->url;
        while (*p != '\0') {
          if (p[0] == '_' && p[1] == '_' && p[2] == 'c') {
            flags |= BS_FETCH_F_IMAGE;
            break;
          }
          ++p;
        }
      }
      if (g_vdc_interlace_on && bs_ui_vdc_vram_kb() == BS_VDC_VRAM_64K) {
        flags |= BS_FETCH_F_KOALA;
      }
    }
#endif
  } else if (t->kind == BS_TAB_BBS) {
#ifdef BREADSURF_NO_TELNET
    show_offline_help("Telnet BBS: press [W] for 40c", t->url);
    return;
#else
    flags |= BS_FETCH_F_TELNET;
    if (bbs_petscii_hint) {
      flags |= BS_FETCH_F_PETSCII;
    }
#endif
  } else {
    return;
  }

  if (bs_fetch_start(&g_fetch, g_tabs.active_index, t->url, flags)) {
#if !defined(BREADSURF_80COL) && !defined(BREADSURF_HOST_TEST)
    if ((g_hw_ovl_ready & 3u) != 0u && !(flags & (BS_FETCH_F_TELNET | BS_FETCH_F_IMAGE))) {
      memset(BS_CFG_STAGE_ADDR, 0, sizeof(bs_hw_stage_t));
      bs_http_set_hw_stage(BS_CFG_STAGE_ADDR);
    } else {
      bs_http_set_hw_stage(NULL);
    }
#endif
    g_tabs.loading = 1u;
    g_tabs.loading_tab = g_tabs.active_index;
    bs_mouse_hw_set_busy(&g_mouse, 1u);
  } else {
    show_offline_help(bs_fetch_err(), t->url);
  }
}

static BS_MAIN_NOINLINE void complete_active_fetch(bs_fetch_state_t st) {
  uint8_t ftab = g_fetch.tab_index;
  uint8_t flags = g_fetch.flags;
#ifdef BREADSURF_80COL
  uint8_t got_koala = g_fetch.img_is_koala;
  uint8_t img_bg = g_fetch.img_bg;
#endif
  bs_tab_t *t = bs_tabs_at(&g_tabs, ftab);

  g_fetch.state = BS_FETCH_IDLE;
  g_tabs.loading = 0u;
  g_tabs.loading_tab = 0xFFu;
  bs_mouse_hw_set_busy(&g_mouse, 0u);

  if (st == BS_FETCH_ERROR) {
    if (ftab == g_tabs.active_index) {
      show_offline_help(bs_fetch_err(), t->url);
    } else {
      bs_tabs_mark_unread(&g_tabs, ftab);
    }
    return;
  }

  t->interrupted = 0u;
#ifdef BREADSURF_80COL
  if (flags & BS_FETCH_F_IMAGE) {
    if (ftab == g_tabs.active_index) {
      g_img_view_active = 1u;
      bs_ui_show_fullscreen_image(got_koala, img_bg);
      bs_sid_play(BS_SFX_DOWNLOAD_OK);
    } else {
      bs_tabs_mark_unread(&g_tabs, ftab);
      bs_sid_play(BS_SFX_UNREAD);
    }
    return;
  }
#endif

#ifdef BREADSURF_VDC
  if (flags & BS_FETCH_F_IMAGE) {
    if (ftab == g_tabs.active_index) {
      g_vdc_img_view_active = 1u;
      bs_ui_vdc_show_bitmap(g_fetch.img_is_koala, g_fetch.img_bg);
      bs_sid_play(BS_SFX_DOWNLOAD_OK);
    } else {
      bs_tabs_mark_unread(&g_tabs, ftab);
      bs_sid_play(BS_SFX_UNREAD);
    }
    return;
  }
#endif

#ifndef BREADSURF_NO_TELNET
  if (flags & BS_FETCH_F_TELNET) {
    g_telnet_petscii = (uint8_t)((flags & BS_FETCH_F_PETSCII) != 0u);
    bs_telnet_filter_init(&g_telnet_filter, g_telnet_petscii);
    bs_doc_clear(&g_doc);
    g_doc.loaded = 1u;
    g_doc_tab = ftab;
    bs_doc_append_line(&g_doc, "Connected! (STOP exits)", BS_COLOR_YELLOW);
    t->scroll_row = 0u;
    g_telnet_active = 1u;
    bs_sid_play(BS_SFX_BEL);
    return;
  }
#else
  (void)flags;
#endif

#if !defined(BREADSURF_80COL) && !defined(BREADSURF_HOST_TEST)
  if ((g_hw_ovl_ready & 3u) != 0u) {
    bs_hw_stage_t *st = (bs_hw_stage_t *)BS_CFG_STAGE_ADDR;
    const bs_extmem_info_t *ei = bs_extmem_info();
    st->lines_base = &g_doc.lines[0][0];
    st->colors_base = &g_doc.line_colors[0];
    st->page_bg_ptr = &g_doc.page_bg;
    st->line_stride = (uint8_t)(BS_PAGE_COLS + 1u);
    st->max_lines = BS_PAGE_MAX_LINES;
    st->hw.extmem_type = (uint8_t)ei->type;
    ((uint16_t *)&st->hw.extmem_kb)[0] = ei->size_kb;
    st->hw.ext_reu_64mb = (ei->ext_reu_segments >= 4u) ? 1u : 0u;
    st->hw.turbo_mhz = ei->turbo_mhz;
    st->viewport_px = 390u;
    if ((g_hw_ovl_ready & 1u) && st->css_len != 0u) {
      bs_asm_run_reu_ovl(0x30u, st);
    }
    if ((g_hw_ovl_ready & 2u) && st->js_len != 0u) {
      bs_asm_run_reu_ovl(0x50u, st);
    }
    bs_http_set_hw_stage(NULL);
  }
#endif

  if (g_doc.status_code != 0u || g_doc.is_https != 0u) {
    t->upstream_https = g_doc.is_https;
  }
  if (g_doc.title[0] != '\0') {
    strncpy(t->title, g_doc.title, BS_TAB_TITLE_MAX);
    t->title[BS_TAB_TITLE_MAX] = '\0';
  }
  t->scroll_row = 0u;
  (void)bs_cache_store(t->extmem_slot, ftab, t->hist_pos, t->url, 0u, &g_doc);
  if (ftab == g_tabs.active_index) {
    g_doc_tab = ftab;
    if (g_doc.has_audio && !bs_sid_is_muted()) {
      bs_sid_music_set(1u);
    }
    bs_sid_play(BS_SFX_DOWNLOAD_OK);
  } else {
    bs_tabs_mark_unread(&g_tabs, ftab);
    bs_sid_play(BS_SFX_UNREAD);
    (void)restore_active_doc_from_cache();
  }
}

static BS_MAIN_NOINLINE uint8_t open_bbs_entry(uint8_t idx) {
#ifdef BREADSURF_NO_TELNET
  (void)idx;
  show_offline_help("Telnet BBS: press [W] for 40c", "about:bbs");
  return 1u;
#else
  const bs_bbs_entry_t *e = bs_bbs_get(idx);
  char dial_url[BS_TAB_URL_MAX];
  bs_tab_t *t;
  if (e == NULL) {
    return 0u;
  }
  strcpy(dial_url, "telnet://");
  strncat(dial_url, e->host, BS_TAB_URL_MAX - 16u);
  strcat(dial_url, ":");
  bs_ui_append_u16(dial_url, BS_TAB_URL_MAX, e->port);
  bs_sid_play(BS_SFX_UNREAD);
  t = bs_tabs_at(&g_tabs, g_tabs.active_index);
  t->kind = BS_TAB_BBS;
  t->upstream_https = 0u;
  strncpy(t->title, e->name, BS_TAB_TITLE_MAX - 1u);
  t->title[BS_TAB_TITLE_MAX - 1u] = '\0';
  strncpy(t->url, dial_url, BS_TAB_URL_MAX - 1u);
  t->url[BS_TAB_URL_MAX - 1u] = '\0';
  navigate_active_tab(e->petscii);
  return 1u;
#endif
}

static BS_MAIN_NOINLINE uint8_t action_open_tab(bs_tab_kind_t kind, const char *title,
                               const char *url, uint8_t is_https) {
  save_active_doc_to_cache();
  if (bs_tabs_open(&g_tabs, kind, title, url) != 0xFFu) {
    bs_tabs_at(&g_tabs, g_tabs.active_index)->upstream_https = is_https;
    bs_sid_play(BS_SFX_TAB_SWITCH);
    return 1u;
  }
  bs_sid_play(BS_SFX_ERROR);
  return 0u;
}

static BS_MAIN_NOINLINE uint8_t action_close_tab(void) {
  uint8_t closing = g_tabs.active_index;
  if (g_fetch.state != BS_FETCH_IDLE && g_fetch.tab_index == closing) {
    cancel_active_fetch(0u);
  }
#ifndef BREADSURF_NO_TELNET
  if (g_telnet_active && g_doc_tab == closing) {
    bs_tcp_close();
    g_telnet_active = 0u;
  }
#endif
  if (bs_tabs_close(&g_tabs, closing)) {
    bs_cache_invalidate_tab(closing);
    if (g_doc_tab == closing) {
      g_doc_tab = 0xFFu;
    }
    (void)restore_active_doc_from_cache();
    bs_sid_play(BS_SFX_UI_CLICK);
    return 1u;
  }
  bs_sid_play(BS_SFX_ERROR);
  return 0u;
}

static BS_MAIN_NOINLINE uint8_t action_toggle_mute(void) {
  bs_sid_set_muted(bs_sid_is_muted() ? 0u : 1u);
  if (!bs_sid_is_muted()) {
    bs_sid_play(BS_SFX_BEL);
  }
  return 1u;
}

static BS_MAIN_NOINLINE uint8_t action_toggle_music(void) {
  if (bs_sid_is_muted()) {
    bs_sid_set_muted(0u);
  }
  bs_sid_music_toggle();
  return 1u;
}

static BS_MAIN_NOINLINE uint8_t action_go_history(uint8_t forward) {
  uint8_t ok;
  save_active_doc_to_cache();
  ok = forward ? bs_tabs_go_forward(&g_tabs, g_tabs.active_index)
               : bs_tabs_go_back(&g_tabs, g_tabs.active_index);
  if (ok) {
    bs_sid_play(BS_SFX_UI_CLICK);
    if (!restore_active_doc_from_cache()) {
      navigate_active_tab(0u);
    }
    return 1u;
  }
  bs_sid_play(BS_SFX_ERROR);
  return 0u;
}

static BS_MAIN_NOINLINE uint8_t action_reload_tab(void) {
  bs_tab_t *t = active_tab();
  bs_cache_invalidate_entry(g_tabs.active_index, t->hist_pos);
  bs_sid_play(BS_SFX_UI_CLICK);
  navigate_active_tab(0u);
  return 1u;
}

static BS_MAIN_NOINLINE uint8_t action_open_preset(uint8_t preset) {
  static const uint8_t kKind[3] = {BS_TAB_WEB, BS_TAB_BBS, BS_TAB_ABOUT};
  static const char *const kTitle[3] = {"Web", "BBS", "Cache"};
  static const char *const kUrl[3] = {
      "https://c64ermu.com/retro", "about:bbs", "about:cache"
  };
  if (preset > 2u) { preset = 2u; }
  return action_open_tab((bs_tab_kind_t)kKind[preset], kTitle[preset],
                         kUrl[preset], (uint8_t)(preset == 0u));
}

static BS_MAIN_NOINLINE uint8_t action_edit_address_bar(void) {
  save_active_doc_to_cache();
  if (bs_ui_edit_address_bar(&g_tabs, &g_mouse)) {
    bs_tabs_nav_push(&g_tabs, g_tabs.active_index, active_tab()->url);
    navigate_active_tab(0u);
    return 1u;
  }
  return 0u;
}

static uint8_t g_m_line;
static uint8_t g_m_col;

static BS_MAIN_NOINLINE void mouse_to_doc_cell(void) {
  uint8_t vp_start =
#ifdef BREADSURF_80COL
      (g_tabs.scroll_mode == BS_SCROLL_SMOOTH) ? 0u : 2u;
#else
      2u;
#endif
  uint8_t row = (uint8_t)(g_mouse.y >> 3);
  uint8_t col =
#if defined(BREADSURF_80COL) || defined(BREADSURF_C128_VDC)
      (uint8_t)(g_mouse.x >> 2);
#else
      (uint8_t)(g_mouse.x >> 3);
#endif
  if (col > 0u) --col;
  if (row < vp_start) row = vp_start;
  g_m_line = (uint8_t)(active_tab()->scroll_row +
                       (uint16_t)(row - vp_start));
  g_m_col = col;
}

static BS_MAIN_NOINLINE uint8_t dispatch_context_menu(void) {
  uint8_t choice = bs_ui_show_context_menu(&g_tabs, &g_mouse);
  if (choice <= 1u) {
    return action_go_history(choice);
  } else if (choice == 2u) {
    return action_reload_tab();
  } else if (choice == 3u) {
    return save_and_chain_dhcp();
  } else if (choice <= 6u) {
    return action_open_preset((uint8_t)(choice - 4u));
  } else if (choice == 7u) {
    return action_toggle_music();
  } else if (choice == 8u) {
    return action_toggle_mute();
  } else if (choice == 9u) {
    (void)action_close_tab();
  }
  return 1u; /* Always redraw after context menu closes (no backing store). */
}

#ifndef BREADSURF_HOST_TEST
extern void bs_asm_copy_to_d000(const uint8_t *src, uint16_t len);

static BS_MAIN_NOINLINE void bs_load_cookies_overlay(uint8_t dev,
                                                     uint8_t *stage) {
  uint16_t len = bs_asm_kernal_load_file("COOKIES.OVL", 11u, dev, stage,
                                         1530u);
  uint16_t plen;
  uint16_t csum;
  if (len < BS_OVL_HEADER_BYTES ||
      stage[0] != 'B' || stage[1] != 'S' ||
      stage[2] != 'O' || stage[3] != 'V' ||
      stage[4] != 1u) {
    return;
  }
  plen = (uint16_t)stage[6] | ((uint16_t)stage[7] << 8);
  csum = (uint16_t)stage[8] | ((uint16_t)stage[9] << 8);
  if (plen == 0u || plen > 1520u ||
      (uint16_t)(BS_OVL_HEADER_BYTES + plen) != len) {
    return;
  }
  if (bs_ovl_checksum(stage + BS_OVL_HEADER_BYTES, plen) != csum) {
    return;
  }
  bs_asm_copy_to_d000(stage + BS_OVL_HEADER_BYTES, plen);
  g_cookies_ovl_ready = 1u;
  bs_cookie_init();
}
#endif

int main(void) {
  bs_extmem_info_t ext;
  bs_dhcp_handoff_t handoff;
  bs_net_cfg_t ncfg;
  bs_nic_type_t nic;
  bs_cfg_t *cfg = (bs_cfg_t *)&g_doc;
  uint8_t returned_from_dhcp = 0u;
  uint8_t cfg_found = 0u;
  uint8_t cfg_module_flags;
  uint8_t cfg_sid_sfx;
  uint8_t cfg_sid_music;
  uint16_t clen;
  uint8_t running = 1u;
  uint8_t dirty = 1u;

  /* Bank out BASIC ROM (and KERNAL ROM on 40-col via $01=$35 trampolines). */
#ifdef BREADSURF_KERNAL_BANKED
  bs_asm_kernal_bank_on();
#else
  *(volatile uint8_t *)0x0001u = 0x36u;
#endif

  g_boot_dev = *(volatile uint8_t *)0x00BAu;
  if (g_boot_dev < 8u) {
    g_boot_dev = 8u;
  }

  /* Consume & clear $0390 DHCP handoff record if present. */
  if (bs_handoff_decode((const uint8_t *)BS_HANDOFF_ADDR, BS_HANDOFF_BYTES,
                        &handoff) &&
      handoff.status != BS_HANDOFF_NONE) {
    returned_from_dhcp = 1u;
    memset((void *)BS_HANDOFF_ADDR, 0, BS_HANDOFF_BYTES);
  } else {
    memset(&handoff, 0, sizeof(handoff));
  }

  bs_sid_init();
  bs_sid_set_ui_clicks(1u);
  bs_extmem_detect(&ext);
  if (ext.type != BS_EXTMEM_NONE) {
#ifdef BREADSURF_KERNAL_BANKED
    bs_load_cookies_overlay(g_boot_dev, BS_CFG_STAGE_ADDR);
#else
    bs_load_cookies_overlay(g_boot_dev, (uint8_t *)&g_doc);
#endif
  }

  /* Load BREADSURF.CFG (via $BC00 low-RAM stage when KERNAL is banked out). */
#ifdef BREADSURF_KERNAL_BANKED
  clen = bs_cfg_load_disk(g_boot_dev, BS_CFG_STAGE_ADDR, BS_CFG_STAGE_BYTES);
  if (clen > 0u && bs_cfg_decode(BS_CFG_STAGE_ADDR, clen, cfg)) {
    cfg_found = 1u;
  } else {
    bs_cfg_defaults(cfg);
  }
#else
  clen = bs_cfg_load_disk(g_boot_dev, (uint8_t *)&g_doc, (uint16_t)sizeof(g_doc));
  if (clen > 0u && bs_cfg_decode((const uint8_t *)&g_doc, clen, cfg)) {
    cfg_found = 1u;
  } else {
    bs_cfg_defaults(cfg);
  }
#endif

  /* Merge fresh $0390 DHCP handoff lease if DHCP.PRG just succeeded. */
  if (returned_from_dhcp && handoff.status == BS_HANDOFF_OK) {
    memcpy(cfg->ip, handoff.ip, 16u); /* ip, netmask, gateway, dns */
    cfg->lease_start_epoch = handoff.lease_start_epoch;
    cfg->lease_t1_sec = handoff.lease_t1_sec;
    cfg->lease_t2_sec = handoff.lease_t2_sec;
    cfg_found = 1u;
  }

  g_net_mode = cfg->net_mode;
  g_dhcp_on_boot = cfg->dhcp_on_boot;
  g_dl_active = cfg->dl_active;
  g_dl_offset = cfg->dl_offset;
  g_lease_start_epoch = cfg->lease_start_epoch;
  g_has_rtc = (handoff.clock_src != 0u)
                  ? handoff.clock_src
                  : ((cfg->lease_start_epoch > 0u) ? 1u : 0u);
  g_t1_rem_sec = (cfg->lease_t1_sec > 65535u) ? 65535u : (uint16_t)cfg->lease_t1_sec;
  g_vbl_hz = (*(volatile uint8_t *)0x02A6u == 0u) ? 60u : 50u;

  memcpy(ncfg.ip, cfg->ip, 20u); /* ip, netmask, gateway, dns, proxy_ip */
  ncfg.proxy_port = cfg->proxy_port;
  ncfg.nic_base = cfg->nic_base;
  bs_net_set_config(&ncfg);

  /* Capture fields before g_doc is reused to stage COOKIES.DAT on 80-col. */
  cfg_module_flags = cfg->module_flags;
  cfg_sid_sfx = cfg->sid_sfx;
  cfg_sid_music = cfg->sid_music;
#ifndef BREADSURF_80COL
  {
    static const char *const kOvlNames[3] = {"CSS.OVL", "JS.OVL", "NTP.OVL"};
    static const uint8_t kOvlHi[3] = {0x30u, 0x50u, 0x80u};
    uint8_t hw_caps =
        (uint8_t)(((cfg->module_flags & BS_MOD_WEB_CSS) ? 1u : 0u) |
                  ((cfg->web_flags & BS_WEB_HW_JS) ? 2u : 0u));
    if (ext.type == BS_EXTMEM_REU && ext.size_kb >= 256u) {
      uint8_t oi;
      uint8_t bit = 1u;
      uint8_t lim = (!cfg_found || cfg->ntp_enabled) ? 3u : 2u;
      for (oi = 0u; oi < lim; ++oi, bit = (uint8_t)(bit << 1)) {
        if (bs_asm_load_bsov_reu(kOvlNames[oi], g_boot_dev, kOvlHi[oi]) ==
            (uint8_t)(5u + oi)) {
          g_hw_ovl_ready |= bit;
        }
      }
    }
    if (!cfg_found) {
      hw_caps |= (uint8_t)(g_hw_ovl_ready & 3u);
    }
    hw_caps &= (uint8_t)(g_hw_ovl_ready & 3u);
    bs_http_set_client_profile(bs_cfg_get_ua_mode(cfg), hw_caps);
  }
#endif

  /* Restore tabs from cfg (or seed default Speed Dial + BBS). */
#ifdef BREADSURF_80COL
  bs_tabs_init(&g_tabs, 80u, ext.size_kb);
  g_tabs.scroll_mode = (bs_scroll_mode_t)(cfg->scroll_mode ? 1u : 0u);
#else
  bs_tabs_init(&g_tabs, 40u, ext.size_kb);
#endif
  if (cfg->tab_count > 0u) {
    bs_cfg_restore_tabs(cfg, &g_tabs);
  } else {
    (void)bs_tabs_open(&g_tabs, BS_TAB_WEB, "Speed", "https://c64ermu.com/retro");
    g_tabs.tabs[0].upstream_https = 1u;
    if (g_tabs.max_tabs >= 2u) {
      (void)bs_tabs_open(&g_tabs, BS_TAB_BBS, "BBS", "about:bbs");
      (void)bs_tabs_activate(&g_tabs, 0u);
    }
  }

#ifndef BREADSURF_HOST_TEST
  if ((cfg_module_flags & BS_MOD_COOKIES) == 0u) {
    g_cookies_ovl_ready = 0u;
  }
  /* Load COOKIES.DAT into the cookie vault only when the module is enabled. */
  if (g_cookies_ovl_ready != 0u) {
    clen = bs_cookie_load_disk(g_boot_dev, BS_COOKIE_STAGE_ADDR,
                               BS_COOKIE_STAGE_BYTES);
    if (clen == BS_COOKIE_DAT_BYTES || clen == BS_COOKIE_DAT16_BYTES) {
      (void)bs_cookie_decode(BS_COOKIE_STAGE_ADDR, clen);
    } else {
      bs_cookie_init();
    }
  }
#endif

  nic = bs_net_init();
  bs_cache_init();
  g_tabs.loading = 0u;
  g_tabs.loading_tab = 0xFFu;
  g_fetch.state = BS_FETCH_IDLE;
  if (!cfg_sid_sfx) {
    bs_sid_set_muted(1u);
  }
  if (cfg_sid_music) {
    bs_sid_music_set(1u);
  }
  /* Auto-chain standalone DHCP.PRG if needed on Ethernet cold boot. */
  if (g_net_mode == BS_NET_MODE_DHCP && !returned_from_dhcp &&
      (nic == BS_NIC_RRNET || nic == BS_NIC_TFE) &&
      (!cfg_found || g_dhcp_on_boot || !bs_net_arp_probe_gateway())) {
    (void)save_and_chain_dhcp();
  }
  bs_doc_clear(&g_doc);

  bs_ui_set_net_meta(g_net_mode, g_has_rtc, (uint32_t)g_t1_rem_sec);
  bs_ui_init();
#ifdef BREADSURF_80COL
  bs_ui_set_scroll_mode(g_tabs.scroll_mode);
#endif
  bs_mouse_hw_init(&g_mouse);
  bs_sid_play(BS_SFX_BOOT);
  bs_sid_play(BS_SFX_BEL);

  while (running) {
#ifdef BREADSURF_80COL
    if (g_img_view_active) {
      bs_asm_wait_vblank();
      bs_sid_tick();
      bs_mouse_hw_poll(&g_mouse);
      if (bs_asm_kernal_getin() != 0u || g_mouse.left_clicked || g_mouse.right_clicked) {
        g_img_view_active = 0u;
        bs_ui_init();
        bs_mouse_hw_init(&g_mouse);
        dirty = 1u;
      }
      continue;
    }
#endif
    if (dirty) {
      bs_ui_render(&g_tabs, &g_doc, g_doc_tab);
      dirty = 0u;
    }
    bs_asm_wait_vblank();
    bs_ui_lock_charset();
    bs_sid_tick();
    bs_mouse_hw_service();

    if (++g_vbl_cnt >= g_vbl_hz) {
      g_vbl_cnt = 0u;
#if !defined(BREADSURF_80COL) && !defined(BREADSURF_HOST_TEST)
      if (((const uint8_t *)&g_ntp_st.now_epoch)[3] != 0u) {
        ++g_ntp_st.now_epoch;
      }
#endif
      if (g_t1_rem_sec > 0u && --g_t1_rem_sec == 0u &&
          g_net_mode == BS_NET_MODE_DHCP &&
          (nic == BS_NIC_RRNET || nic == BS_NIC_TFE)) {
        (void)save_and_chain_dhcp();
        dirty = 1u;
      }
    }

#ifndef BREADSURF_NO_TELNET
    if (g_telnet_active) {
      const uint8_t *rx_ptr = NULL;
      int16_t n = bs_tcp_poll_rx(&rx_ptr);
      if (n > 0) {
        uint16_t rlen = 0u;
        uint16_t tlen = bs_telnet_filter_rx(
            &g_telnet_filter, rx_ptr, (uint16_t)n, g_tx_tmp, sizeof(g_tx_tmp),
            g_iac_reply, sizeof(g_iac_reply), &rlen);
        if (rlen > 0u) {
          (void)bs_tcp_send(g_iac_reply, rlen);
        }
        if (tlen > 0u) {
          bs_doc_append_stream(&g_doc, g_tx_tmp, tlen, BS_COLOR_LIGHTGREEN);
          if (g_doc.line_count > 22u) {
            bs_tabs_at(&g_tabs, g_doc_tab)->scroll_row = (uint16_t)(g_doc.line_count - 22u);
          }
          if (g_tabs.active_index != g_doc_tab) {
            bs_tabs_mark_unread(&g_tabs, g_doc_tab);
          }
          dirty = 1u;
        }
      } else if (n < 0) {
        bs_doc_append_line(&g_doc, "[Connection closed]", BS_COLOR_YELLOW);
        g_telnet_active = 0u;
        dirty = 1u;
      }
    }
#endif

    if (g_page_sel.dragging) {
      mouse_to_doc_cell();
      if (g_mouse.left_down) {
        if (g_m_line != g_page_sel.end_line || g_m_col != g_page_sel.end_col) {
          bs_psel_update(g_m_line, g_m_col);
          dirty = 1u;
        }
      } else {
        if (!bs_psel_finish()) {
          /* Simple click without drag: activate link on clicked line. */
          uint8_t k;
          for (k = 0u; k < g_doc.link_count; ++k) {
            if (g_doc.links[k].line == g_page_sel.start_line) {
              save_active_doc_to_cache();
              bs_tabs_nav_push(&g_tabs, g_tabs.active_index, g_doc.links[k].href);
              bs_sid_play(BS_SFX_UI_CLICK);
              navigate_active_tab(0u);
              dirty = 1u;
              break;
            }
          }
        } else {
          dirty = 1u;
        }
      }
    }

    if (g_mouse.left_clicked) {
      bs_hit_result_t hit;
#ifdef BREADSURF_80COL
      uint8_t vp_start = (g_tabs.scroll_mode == BS_SCROLL_SMOOTH) ? 0u : 2u;
      uint8_t vp_end = (g_tabs.scroll_mode == BS_SCROLL_SMOOTH) ? 19u : 23u;
#else
      const uint8_t vp_start = 2u;
      const uint8_t vp_end = 23u;
#endif
      uint8_t click_row = (uint8_t)(g_mouse.y >> 3);
      g_mouse.left_clicked = 0u;
      bs_mouse_hit_test(&g_tabs, g_mouse.x, g_mouse.y, &hit);

      if (g_doc.loaded && g_doc_tab == g_tabs.active_index &&
          active_tab()->kind == BS_TAB_WEB &&
          click_row >= vp_start && click_row <= vp_end) {
        mouse_to_doc_cell();
        bs_psel_begin(g_m_line, g_m_col);
        dirty = 1u;
        continue;
      }
      if (g_page_sel.active) {
        bs_psel_clear();
        dirty = 1u;
      }

      if (hit.kind == BS_HIT_TAB) {
        if (hit.index < BS_MAX_TABS_HARD && bs_tabs_at(&g_tabs, hit.index)->in_use) {
          switch_to_tab(hit.index);
          bs_sid_play(BS_SFX_UI_CLICK);
          dirty = 1u;
        }
      } else if (hit.kind == BS_HIT_NEW_TAB) {
        dirty = action_open_preset(0u);
      } else if (hit.kind == BS_HIT_STOP) {
        cancel_active_fetch(1u);
        dirty = 1u;
      } else if (hit.kind == BS_HIT_ADDR_BAR) {
        bs_sid_play(BS_SFX_UI_CLICK);
        dirty = action_edit_address_bar();
      } else if (hit.kind == BS_HIT_BBS_ENTRY) {
        if (open_bbs_entry(hit.index)) {
          dirty = 1u;
        }
      } else if (hit.kind == BS_HIT_SHORTCUT &&
                 !(g_doc.loaded && g_doc_tab == g_tabs.active_index)) {
        if (hit.index <= BS_SHORTCUT_OPEN_CACHE) {
          dirty = action_open_preset(hit.index);
        } else if (hit.index == BS_SHORTCUT_CTX_MENU) {
          dirty = dispatch_context_menu();
        } else if (hit.index == BS_SHORTCUT_TOGGLE_SID) {
          dirty = action_toggle_mute();
        } else if (hit.index == BS_SHORTCUT_CLOSE_TAB) {
          dirty = action_close_tab();
        } else if (hit.index == BS_SHORTCUT_EXIT) {
          running = 0u;
        }
      } else if (hit.kind == BS_HIT_SID_TOGGLE) {
        dirty = action_toggle_mute();
      }
    } else if (g_mouse.right_clicked) {
      g_mouse.right_clicked = 0u;
      if (dispatch_context_menu()) {
        dirty = 1u;
      }
    }

    if (g_fetch.state != BS_FETCH_IDLE) {
      if (*(volatile uint8_t *)0x0091u == 0x7Fu) {
        cancel_active_fetch(1u);
        dirty = 1u;
      } else {
        bs_fetch_state_t fst = bs_fetch_step(&g_fetch, &g_doc);
        if (fst == BS_FETCH_DONE || fst == BS_FETCH_ERROR) {
          complete_active_fetch(fst);
          dirty = 1u;
        }
      }
    }

    if (!g_mouse.left_down && !g_mouse.right_down) {
      uint8_t uk = bs_asm_kernal_getin();
      if (uk != 0u && !bs_is_case_switch_char(uk)) {
        uint8_t ak = bs_petscii_to_ascii(uk);

#ifndef BREADSURF_NO_TELNET
        if (g_telnet_active && g_doc_tab == g_tabs.active_index) {
          if (uk == BS_KEY_STOP) {
            bs_tcp_close();
            g_telnet_active = 0u;
            bs_doc_append_line(&g_doc, "[Disconnected]", BS_COLOR_YELLOW);
            dirty = 1u;
          } else if (uk == BS_KEY_F7) {
            if (dispatch_context_menu()) {
              dirty = 1u;
            }
          } else if (uk == BS_KEY_ENTER) {
            uint8_t crlf[2] = {0x0Du, 0x0Au};
            (void)bs_tcp_send(crlf, g_telnet_petscii ? 1u : 2u);
          } else {
            uint8_t out_b = g_telnet_petscii ? uk : ak;
            (void)bs_tcp_send(&out_b, 1u);
          }
          continue;
        }
#endif

#ifdef BREADSURF_VDC
        if (g_vdc_img_view_active) {
          g_vdc_img_view_active = 0u;
          bs_ui_vdc_restore_text();
          bs_sid_play(BS_SFX_UI_CLICK);
          dirty = 1u;
          continue;
        }
#endif
        if (uk == BS_KEY_CBM_C) {
          if (g_page_sel.active && bs_psel_copy(&g_doc) > 0u) {
            bs_sid_play(BS_SFX_UI_CLICK);
          }
        } else if (uk == BS_KEY_CBM_V) {
          if (bs_clip_len() > 0u) {
            bs_sid_play(BS_SFX_UI_CLICK);
            dirty = action_edit_address_bar();
          }
        } else if (uk == BS_KEY_CURS_DOWN) {
          bs_tab_t *t = active_tab();
#ifdef BREADSURF_80COL
          if (bs_ui_scroll_step_y(1, t, g_doc.loaded ? g_doc.line_count : 25u)) {
            dirty = 1u;
          }
#else
          if (g_doc.loaded && g_doc_tab == g_tabs.active_index &&
              t->scroll_row + 22u < g_doc.line_count) {
            t->scroll_row += 1u;
            dirty = 1u;
          }
#endif
        } else if (uk == BS_KEY_CURS_UP) {
          bs_tab_t *t = active_tab();
#ifdef BREADSURF_80COL
          if (bs_ui_scroll_step_y(-1, t, g_doc.loaded ? g_doc.line_count : 25u)) {
            dirty = 1u;
          }
#else
          if (t->scroll_row > 0u) {
            t->scroll_row -= 1u;
            dirty = 1u;
          }
#endif
        } else if (uk == BS_KEY_CURS_LEFT || uk == BS_KEY_DEL || ak == '[') {
#ifdef BREADSURF_80COL
          if (uk == BS_KEY_CURS_LEFT && bs_ui_get_horiz_scroll()) {
            dirty = bs_ui_scroll_step_x(-1);
          } else {
            dirty = action_go_history(0u);
          }
#else
          dirty = action_go_history(0u);
#endif
        } else if (uk == BS_KEY_CURS_RIGHT || ak == ']') {
#ifdef BREADSURF_80COL
          if (uk == BS_KEY_CURS_RIGHT && bs_ui_get_horiz_scroll()) {
            dirty = bs_ui_scroll_step_x(1);
          } else {
            dirty = action_go_history(1u);
          }
#else
          dirty = action_go_history(1u);
#endif
        } else if (ak >= '1' && ak <= '8') {
          uint8_t target = (uint8_t)(ak - '1');
          if (target < BS_MAX_TABS_HARD && bs_tabs_at(&g_tabs, target)->in_use) {
            switch_to_tab(target);
            dirty = 1u;
          }
        } else if (ak == 'l' || ak == 'g') {
          dirty = action_edit_address_bar();
        } else if (ak == 'r') {
          dirty = action_reload_tab();
        } else if (ak == 'd') {
          dirty = save_and_chain_dhcp();
#ifndef BREADSURF_80COL
        } else if (ak == 'p') {
          dirty = save_and_chain_prg("PROTOCOLS", 9u,
#ifdef BREADSURF_VDC
                                     128u
#else
                                     40u
#endif
          );
#endif
        } else if (ak == 'w') {
#if defined(BREADSURF_80COL) || defined(BREADSURF_VDC)
          dirty = save_and_chain_prg("BREADSURF", 9u, 40u);
#else
          dirty = save_and_chain_prg("BREADSURF80", 11u, 80u);
#endif
#ifdef BREADSURF_80COL
        } else if (ak == 's') {
          bs_ui_toggle_scroll_mode();
          g_tabs.scroll_mode = (bs_scroll_mode_t)bs_ui_get_scroll_mode();
          dirty = 1u;
        } else if (ak == 'h') {
          bs_ui_toggle_horiz_scroll();
          dirty = 1u;
        } else if (ak == 'i') {
          g_img_koala_mode = g_img_koala_mode ? 0u : 1u;
          bs_sid_play(BS_SFX_UI_CLICK);
          bs_ui_status_banner(g_img_koala_mode ? "Img: Koala" : "Img: Hi-Res");
        } else if (ak == 'v') {
          bs_ui_status_banner("Source: WEB.OVL");
#endif
#ifdef BREADSURF_VDC
        } else if (ak == 'i') {
          if (bs_ui_vdc_vram_kb() == BS_VDC_VRAM_64K) {
            g_vdc_interlace_on = g_vdc_interlace_on ? 0u : 1u;
            (void)bs_ui_vdc_set_interlace(g_vdc_interlace_on);
            bs_sid_play(BS_SFX_UI_CLICK);
            dirty = 1u;
          } else {
            bs_ui_status_banner("80x50i needs 64K VDC");
          }
#endif
        } else if (ak == '+' || ak == 'n') {
          dirty = action_open_preset(0u);
        } else if (ak == 'b') {
          bs_tab_t *bt = active_tab();
          if (bt->kind == BS_TAB_BBS && strcmp(bt->url, "about:bbs") != 0) {
            strcpy(bt->title, "BBS");
            strcpy(bt->url, "about:bbs");
            g_doc_tab = 0xFFu;
            dirty = 1u;
          } else {
            dirty = action_open_preset(1u);
          }
        } else if (ak == 'c') {
          dirty = action_open_preset(2u);
        } else if (ak == 'x') {
          dirty = action_close_tab();
        } else if (ak == 'u') {
          dirty = action_toggle_music();
        } else if (ak == 'm') {
          dirty = action_toggle_mute();
        } else if (uk == BS_KEY_F7) {
          dirty = dispatch_context_menu();
        } else if (uk == BS_KEY_STOP || uk == BS_KEY_ESC) {
          if (g_fetch.state != BS_FETCH_IDLE) {
            cancel_active_fetch(1u);
            dirty = 1u;
          }
        } else if (ak == 'q') {
          running = 0u;
        }
      }
    }
  }

#ifndef BREADSURF_NO_TELNET
  if (g_telnet_active) {
    bs_tcp_close();
  }
#endif
  bs_mouse_hw_shutdown(&g_mouse);
  bs_ui_shutdown_video();
#ifdef BREADSURF_KERNAL_BANKED
  bs_asm_kernal_bank_off();
#endif
  *(volatile uint8_t *)0x0291u = 0x00u;
  bs_sid_set_muted(1u);
  bs_asm_clear_screen();
  *(volatile uint8_t *)0x0001u = 0x37u;
  return 0;
}
