/*
 * BreadSurf 64 - On-Demand Hardware-Aware Feature & Budget Configurator
 * (SETUP.PRG, <= 16 KiB, zero resident cost inside browser binaries)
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

#include "breadsurf/bs_cfg.h"
#include "breadsurf/bs_setup.h"
#include "breadsurf/c128_vdc.h"
#include "breadsurf/c64_hw.h"
#include "breadsurf/c64_vdc.h"
#include "breadsurf/extmem.h"

#include <stdint.h>
#include <string.h>

#define SCR_RAM ((volatile uint8_t *)0x0400u)
#define COL_RAM ((volatile uint8_t *)0xD800u)

static bs_cfg_t g_cfg;
static bs_cfg_t g_cfg_bak;
static uint8_t g_cfg_buf[4096];
static char g_line[40];
static bs_hw_profile_t g_hw;
static bs_extmem_info_t g_ext;
static bs_budget_report_t g_rep;

static uint8_t ch_to_scr(char c) {
  uint8_t ch = (uint8_t)c;
  if (ch >= 0x61u && ch <= 0x7Au) { return (uint8_t)(ch - 0x60u); }
  if (ch >= 0x41u && ch <= 0x5Au) { return ch; }
  if (ch >= 0x20u && ch <= 0x3Fu) { return ch; }
  if (ch == 0x5Bu || ch == 0x5Du) { return (uint8_t)(ch - 0x40u); }
  return 0x20u;
}

static void clear_console(void) {
  bs_asm_clear_screen();
  if (g_hw.vdc_available) {
    bs_vdc_con_clear();
  }
}

static void print_row(uint8_t row, uint8_t col, const char *s) {
  {
    uint16_t off = (uint16_t)row * 40u;
    uint8_t i;
    for (i = 0u; i < 40u; ++i) {
      SCR_RAM[off + i] = 0x20u;
      COL_RAM[off + i] = BS_COLOR_WHITE;
    }
    i = 0u;
    while (s[i] != '\0' && i < 38u) {
      SCR_RAM[off + i] = ch_to_scr(s[i]);
      COL_RAM[off + i] = col;
      ++i;
    }
  }
  if (g_hw.vdc_available) {
    bs_vdc_con_print_row(row, col, s);
  }
}

static void l_clr(void) { g_line[0] = '\0'; }

static void l_add(const char *s) {
  uint8_t n = (uint8_t)strlen(g_line);
  while (*s != '\0' && n < 38u) {
    g_line[n++] = *s++;
  }
  g_line[n] = '\0';
}

static void l_u16(uint16_t v) {
  static const uint16_t kPow[4] = {10000u, 1000u, 100u, 10u};
  uint8_t started = 0u;
  uint8_t i;
  uint8_t n = (uint8_t)strlen(g_line);
  for (i = 0u; i < 4u; ++i) {
    uint8_t d = 0u;
    while (v >= kPow[i]) {
      v = (uint16_t)(v - kPow[i]);
      ++d;
    }
    if (d != 0u || started) {
      started = 1u;
      if (n < 38u) { g_line[n++] = (char)('0' + d); }
    }
  }
  if (n < 38u) { g_line[n++] = (char)('0' + v); }
  g_line[n] = '\0';
}

static void render_setup(const char *notice) {
  const char *ext_s = (g_ext.type == BS_EXTMEM_REU) ? "REU" :
                      (g_ext.type == BS_EXTMEM_GEORAM) ? "GEO" : "64K";
  bs_setup_eval_budget(&g_hw, &g_cfg, &g_rep);

  clear_console();
  print_row(0u, BS_COLOR_YELLOW, "BreadSurf Hardware & Feature Setup");

  l_clr();
  l_add("HW:");
  if (g_hw.vdc_available) {
    l_add("C128 VDC:");
    l_u16((uint16_t)g_hw.vdc_vram_kb);
    l_add("K ");
  } else {
    l_add("C64 ");
  }
  l_add(ext_s);
  if (g_ext.ext_reu_segments >= 4u) {
    l_add(":64M ");
  } else if (g_ext.size_kb > 0u) {
    l_add(":");
    l_u16(g_ext.size_kb);
    l_add("K ");
  }
  l_add("T");
  l_u16((uint16_t)g_rep.hw_tier);
  l_add(" ");
  l_u16((uint16_t)g_hw.turbo_mhz);
  l_add("MHz");
  print_row(1u, BS_COLOR_CYAN, g_line);

  /* Live Budget Status Bar */
  l_clr();
  if (g_rep.fits) {
    l_add("RAM:");
    l_u16(g_rep.res_used);
    l_add("/");
    l_u16(g_rep.res_budget);
    l_add("B [OK]");
    print_row(2u, BS_COLOR_LIGHTGREEN, g_line);
  } else {
    l_add("OVER BUDGET +");
    l_u16(g_rep.overrun_bytes);
    l_add("B [SAVE BLOCKED]");
    print_row(2u, BS_COLOR_LIGHTRED, g_line);
  }

  l_clr();
  l_add("[1] Display: ");
  if (g_cfg.cols == BS_COLS_VDC) {
    l_add(g_hw.vdc_available ? "C128 VDC (80c 2MHz)" : "80-col (fallback)");
  } else {
    l_add(g_cfg.cols == BS_COLS_80 ? "80-col Hi-Res" : "40-col Text");
  }
  print_row(4u, BS_COLOR_WHITE, g_line);

  l_clr();
  l_add("[2] VDC Mode: ");
  l_add(bs_vdc_mode_name(g_cfg.vdc_mode));
  l_add(" (");
  l_add(bs_vdc_mode_name(bs_vdc_resolve_mode(g_cfg.vdc_mode, g_hw.vdc_vram_kb)));
  l_add(")");
  print_row(6u, g_hw.vdc_available ? BS_COLOR_WHITE : BS_COLOR_GRAY2, g_line);

  l_clr();
  l_add("[3] Net:");
  l_add(g_cfg.net_mode ? "Static" : "DHCP");
  l_add("  [4] BootDHCP:");
  l_add(g_cfg.dhcp_on_boot ? "ON" : "OFF");
  print_row(8u, BS_COLOR_WHITE, g_line);

  l_clr();
  l_add("[5] Tabs: ");
  l_u16((uint16_t)g_rep.effective_tabs);
  l_add("/");
  l_u16((uint16_t)g_rep.max_tabs);
  l_add(" max");
  print_row(10u, BS_COLOR_WHITE, g_line);

  l_clr();
  l_add("[6] Web: RT:");
  l_add((g_cfg.web_flags & BS_WEB_RICHTEXT) ? "Y" : "N");
  l_add(" Fr:");
  l_add((g_cfg.web_flags & BS_WEB_FRAMES) ? "Y" : "N");
  l_add(" Im:");
  l_add((g_cfg.web_flags & BS_WEB_IMAGES) ? "Y" : "N");
  l_add(" Bl:");
  l_add((g_cfg.web_flags & BS_WEB_BLINK) ? "Y" : "N");
  print_row(12u, BS_COLOR_CYAN, g_line);

  l_clr();
  l_add("[C] Ck:");
  l_add((g_cfg.module_flags & BS_MOD_COOKIES) ? "ON " : "OFF");
  l_add(" [E] CSS:");
  l_add((g_cfg.module_flags & BS_MOD_WEB_CSS) ? "ON " : "OFF");
  l_add(" [T] NTP:");
  l_add(g_cfg.ntp_enabled ? "ON" : "OFF");
  print_row(14u, BS_COLOR_CYAN, g_line);

  l_clr();
  l_add("[U] UA:");
  {
    uint8_t ua = bs_cfg_get_ua_mode(&g_cfg);
    l_add(ua == BS_UA_MOBILE ? "Mobile " : (ua == BS_UA_DESKTOP ? "Desk   " : "BreadSf"));
  }
  l_add(" [J] HW-JS:");
  l_add((g_cfg.web_flags & BS_WEB_HW_JS) ? "ON" : "OFF");
  print_row(15u, BS_COLOR_CYAN, g_line);

  l_clr();
  l_add("[7] SID Audio: ");
  l_add(!g_cfg.sid_sfx ? "Muted" : (g_cfg.sid_music ? "SFX+Music" : "SFX Only"));
  print_row(16u, BS_COLOR_WHITE, g_line);

  l_clr();
  l_add("[8] Proto: T:");
  l_add((g_cfg.module_flags & BS_MOD_TELNET) ? "Y" : "N");
  l_add(" G:");
  l_add((g_cfg.module_flags & BS_MOD_GOPHER) ? "Y" : "N");
  l_add(" F:");
  l_add((g_cfg.module_flags & BS_MOD_FTP) ? "Y" : "N");
  l_add(" [9] Delay:");
  l_u16((uint16_t)g_cfg.boot_delay_sec);
  l_add("s");
  print_row(18u, BS_COLOR_WHITE, g_line);

  print_row(20u, BS_COLOR_YELLOW, "[A] Auto Recommend for this HW");
  print_row(22u, BS_COLOR_LIGHTGREEN, "[B/RET] Save & Boot  [Q] Discard");
  if (notice != NULL) {
    print_row(23u, BS_COLOR_LIGHTRED, notice);
  }
}

static void save_and_handoff(uint8_t dev) {
  bs_dhcp_handoff_t h;
  uint8_t buf[BS_HANDOFF_BYTES];
  uint16_t enc = bs_cfg_encode(&g_cfg, g_cfg_buf, sizeof(g_cfg_buf));
  if (enc > 0u) {
    (void)bs_cfg_save_extmem(g_cfg_buf, enc);
    (void)bs_cfg_save_disk(dev, g_cfg_buf, enc);
  }
  memset(&h, 0, sizeof(h));
  memcpy(h.ip, g_cfg.ip, 4u);
  memcpy(h.netmask, g_cfg.netmask, 4u);
  memcpy(h.gateway, g_cfg.gateway, 4u);
  memcpy(h.dns, g_cfg.dns, 4u);
  h.lease_start_epoch = g_cfg.lease_start_epoch;
  h.lease_t1_sec = g_cfg.lease_t1_sec;
  h.lease_t2_sec = g_cfg.lease_t2_sec;
  h.status = BS_HANDOFF_OK;
  if (bs_handoff_encode(&h, buf, sizeof(buf)) == BS_HANDOFF_BYTES) {
    memcpy((void *)BS_HANDOFF_ADDR, buf, BS_HANDOFF_BYTES);
  }
}

int main(void) {
  uint8_t dev = *(volatile uint8_t *)0x00BAu;
  uint16_t clen;
  const char *notice = NULL;

  if (dev < 8u) {
    dev = 8u;
  }

  *(volatile uint8_t *)0x0001u = 0x36u;
  *(volatile uint8_t *)0xD020u = BS_COLOR_BLUE;
  *(volatile uint8_t *)0xD021u = BS_COLOR_BLACK;
  *(volatile uint8_t *)0x0291u = 0x80u;
  *(volatile uint8_t *)0xD018u = 0x17u;

  bs_cfg_defaults(&g_cfg);
  bs_extmem_detect(&g_ext);
  memset(&g_hw, 0, sizeof(g_hw));
  g_hw.extmem_type = (uint8_t)g_ext.type;
  g_hw.extmem_kb = bs_extmem_total_kb(&g_ext);
  g_hw.ext_reu_64mb = (g_ext.ext_reu_segments >= 4u) ? 1u : 0u;
  g_hw.turbo_mhz = g_ext.turbo_mhz;
  g_hw.vdc_available = bs_vdc_detect();
  g_hw.vdc_vram_kb = g_hw.vdc_available ? bs_vdc_detect_vram_kb() : 0u;

  bs_asm_clear_screen();
  if (g_hw.vdc_available) {
    bs_vdc_con_init();
  }

  clen = bs_cfg_load_disk(dev, g_cfg_buf, sizeof(g_cfg_buf));
  if (clen == 0u) {
    clen = bs_cfg_load_extmem(g_cfg_buf, sizeof(g_cfg_buf));
  }
  if (clen == 0u || !bs_cfg_decode(g_cfg_buf, clen, &g_cfg)) {
    bs_cfg_defaults(&g_cfg);
    bs_setup_recommend_cfg(&g_hw, &g_cfg);
  }
  g_cfg_bak = g_cfg;

  render_setup(NULL);

  for (;;) {
    uint8_t k = bs_asm_kernal_getin();
    if (k == 0u) {
      bs_asm_wait_vblank();
      continue;
    }
    notice = NULL;
    if (k == '1') {
      g_cfg.cols = bs_display_cols_cycle(g_cfg.cols, g_hw.vdc_available);
      g_cfg.module_flags &= (uint8_t)(~BS_MOD_AUTO_PRESET);
    } else if (k == '2' && g_hw.vdc_available) {
      g_cfg.vdc_mode = bs_vdc_mode_cycle(g_cfg.vdc_mode);
    } else if (k == '3') {
      g_cfg.net_mode = g_cfg.net_mode ? 0u : 1u;
    } else if (k == '4') {
      g_cfg.dhcp_on_boot = g_cfg.dhcp_on_boot ? 0u : 1u;
    } else if (k == '5') {
      uint8_t max_t = bs_setup_max_tabs(&g_hw, g_cfg.cols);
      uint8_t cur = g_cfg.tab_limit ? g_cfg.tab_limit : 1u;
      g_cfg.tab_limit = (cur >= max_t) ? 1u : (uint8_t)(cur + 1u);
      g_cfg.module_flags &= (uint8_t)(~BS_MOD_AUTO_PRESET);
    } else if (k == '6') {
      /* Cycle granular web profile while preserving UA + HW-JS flags. */
      uint8_t keep = (uint8_t)(g_cfg.web_flags & 0xE0u);
      uint8_t low = (uint8_t)(g_cfg.web_flags & 0x1Fu);
      if (low == BS_WEB_DEFAULT) {
        low = (uint8_t)(BS_WEB_RICHTEXT | BS_WEB_FRAMES | BS_WEB_BLINK);
      } else if (low & BS_WEB_FRAMES) {
        low = BS_WEB_RICHTEXT;
      } else {
        low = BS_WEB_DEFAULT;
      }
      g_cfg.web_flags = (uint8_t)(keep | low);
      g_cfg.module_flags &= (uint8_t)(~BS_MOD_AUTO_PRESET);
    } else if (k == 'U' || k == 'u' || k == 0xD5u) {
      uint8_t ua = bs_cfg_get_ua_mode(&g_cfg);
      ua = (ua >= BS_UA_DESKTOP) ? BS_UA_BREADSURF : (uint8_t)(ua + 1u);
      bs_cfg_set_ua_mode(&g_cfg, ua);
      g_cfg.module_flags &= (uint8_t)(~BS_MOD_AUTO_PRESET);
    } else if (k == 'J' || k == 'j' || k == 0xCAu) {
      g_cfg.web_flags ^= BS_WEB_HW_JS;
      g_cfg.module_flags &= (uint8_t)(~BS_MOD_AUTO_PRESET);
    } else if (k == 'C' || k == 'c' || k == 0xC3u) {
      g_cfg.module_flags ^= BS_MOD_COOKIES;
      g_cfg.module_flags &= (uint8_t)(~BS_MOD_AUTO_PRESET);
    } else if (k == 'E' || k == 'e' || k == 0xC5u) {
      g_cfg.module_flags ^= BS_MOD_WEB_CSS;
      g_cfg.module_flags &= (uint8_t)(~BS_MOD_AUTO_PRESET);
    } else if (k == 'T' || k == 't' || k == 0xD4u) {
      g_cfg.ntp_enabled = g_cfg.ntp_enabled ? 0u : 1u;
      g_cfg.module_flags &= (uint8_t)(~BS_MOD_AUTO_PRESET);
    } else if (k == '7') {
      if (!g_cfg.sid_sfx) {
        g_cfg.sid_sfx = 1u; g_cfg.sid_music = 0u;
        g_cfg.module_flags &= (uint8_t)(~BS_MOD_SID_MUSIC);
      } else if (!g_cfg.sid_music) {
        g_cfg.sid_music = 1u;
        g_cfg.module_flags |= BS_MOD_SID_MUSIC;
      } else {
        g_cfg.sid_sfx = 0u; g_cfg.sid_music = 0u;
        g_cfg.module_flags &= (uint8_t)(~BS_MOD_SID_MUSIC);
      }
      g_cfg.module_flags &= (uint8_t)(~BS_MOD_AUTO_PRESET);
    } else if (k == '8') {
      uint8_t p = (uint8_t)(g_cfg.module_flags & (BS_MOD_TELNET | BS_MOD_GOPHER | BS_MOD_FTP));
      g_cfg.module_flags &= (uint8_t)(~(BS_MOD_TELNET | BS_MOD_GOPHER | BS_MOD_FTP | BS_MOD_AUTO_PRESET));
      if (p == 0u) {
        g_cfg.module_flags |= BS_MOD_TELNET;
      } else if (p == BS_MOD_TELNET) {
        g_cfg.module_flags |= (BS_MOD_TELNET | BS_MOD_GOPHER | BS_MOD_FTP);
      }
    } else if (k == '9') {
      g_cfg.boot_delay_sec = (g_cfg.boot_delay_sec >= BS_BOOT_DELAY_MAX)
                                 ? 0u
                                 : (uint8_t)(g_cfg.boot_delay_sec + 1u);
    } else if (k == 'A' || k == 'a' || k == 0xC1u) {
      bs_setup_recommend_cfg(&g_hw, &g_cfg);
      notice = "Recommended preset applied!";
    } else if (k == 'B' || k == 'b' || k == 0xC2u || k == 0x0Du) {
      bs_setup_eval_budget(&g_hw, &g_cfg, &g_rep);
      if (!g_rep.fits) {
        notice = "Over budget! Trim features or press [A]";
        render_setup(notice);
        continue;
      }
      save_and_handoff(dev);
      break;
    } else if (k == 'Q' || k == 'q' || k == 0xD1u || k == 0x03u) {
      g_cfg = g_cfg_bak;
      break;
    } else {
      continue;
    }
    render_setup(notice);
  }

  clear_console();
  {
    bs_boot_target_t target =
        bs_boot_target_for_cols(g_cfg.cols, g_hw.vdc_available);
    const char *name = bs_boot_target_name(target);
    uint8_t nlen = (target == BS_BOOT_TARGET_128) ? 12u :
                   (target == BS_BOOT_TARGET_80) ? 11u : 9u;
    l_clr();
    l_add("Launching ");
    l_add(name);
    l_add("...");
    print_row(11u, BS_COLOR_WHITE, g_line);
    if (bs_asm_chain_load(name, nlen, dev) == 0u &&
        target != BS_BOOT_TARGET_40) {
      (void)bs_asm_chain_load("BREADSURF", 9u, dev);
    }
  }
  *(volatile uint8_t *)0x0291u = 0x00u;
  *(volatile uint8_t *)0x0001u = 0x37u;
  return 0;
}
