/*
 * BreadSurf 64/128 - Smart Universal Hardware-Detecting Launcher (LAUNCHER.PRG)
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
 * @file launcher_main.c
 * @brief Lean standalone universal launcher (<= 16 KiB) packaged in
 *        breadsurf.d81. Probes C128 8563/8568 VDC (16K/64K), REU/GeoRAM, and
 *        BREADSURF.CFG, then chain-loads BREADSURF128, BREADSURF80, or
 *        BREADSURF (with instant [S] Setup / [P] Protocols / [D] DHCP override).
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
static uint8_t g_cfg_buf[4096];
static bs_hw_profile_t g_hw;
static bs_extmem_info_t g_ext;

static uint8_t ch_to_scr(char c) {
  uint8_t ch = (uint8_t)c;
  if (ch >= 0x61u && ch <= 0x7Au) return (uint8_t)(ch - 0x60u);
  if (ch >= 0x41u && ch <= 0x5Au) return ch;
  if (ch >= 0x20u && ch <= 0x3Fu) return ch;
  if (ch == 0x5Bu || ch == 0x5Du) return (uint8_t)(ch - 0x40u);
  return 0x20u;
}

static void put_row(uint8_t row, uint8_t color, const char *s) {
  {
    uint16_t off = (uint16_t)row * 40u;
    uint8_t i = 0u;
    while (s[i] != '\0' && i < 38u) {
      SCR_RAM[off + 1u + i] = ch_to_scr(s[i]);
      COL_RAM[off + 1u + i] = color;
      ++i;
    }
  }
  if (g_hw.vdc_available) {
    bs_vdc_con_print_row(row, color, s);
  }
}

int main(void) {
  uint8_t dev = *(volatile uint8_t *)0x00BAu;
  uint8_t cfg_found = 0u;
  uint16_t clen;
  bs_boot_target_t target;
  const char *name;
  uint8_t nlen;
  uint8_t f;

  if (dev < 8u || dev > 11u) {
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
  g_hw.vdc_vram_kb =
      g_hw.vdc_available ? bs_vdc_detect_vram_kb() : BS_VDC_VRAM_16K;

  bs_asm_clear_screen();
  if (g_hw.vdc_available) {
    bs_vdc_con_init();
  }

  put_row(1u, BS_COLOR_YELLOW, "BreadSurf Universal Smart Launcher");
  put_row(2u, BS_COLOR_LIGHTBLUE, "------------------------------------");

  clen = bs_cfg_load_disk(dev, g_cfg_buf, sizeof(g_cfg_buf));
  if (clen > 0u && bs_cfg_decode(g_cfg_buf, clen, &g_cfg)) {
    cfg_found = 1u;
  }

  target = bs_launcher_select_target(&g_hw, &g_cfg, cfg_found);
  name = bs_boot_target_name(target);
  nlen = (uint8_t)strlen(name);

  put_row(4u, BS_COLOR_CYAN,
          g_hw.vdc_available ? "Detected: C128 8563 VDC"
                             : (g_ext.size_kb >= 256u ? "Detected: C64 + ExtRAM"
                                                      : "Detected: C64 64K"));
  put_row(6u, BS_COLOR_WHITE,
          cfg_found ? "Config:   BREADSURF.CFG loaded"
                    : "Config:   Auto-recommended");
  put_row(8u, BS_COLOR_LIGHTGREEN, "Booting:");
  put_row(9u, BS_COLOR_YELLOW, name);
  put_row(12u, BS_COLOR_GRAY3, "[S] Setup   [D] DHCP   [P] Protocols");

  /* Brief 10-frame key grace window so hotkeys work without slowing boot. */
  for (f = 0u; f < 10u; ++f) {
    uint8_t k = bs_asm_kernal_getin();
    if (k == 'S' || k == 's' || k == 0xD3u || k == 0x85u) {
      (void)bs_asm_chain_load("SETUP", 5u, dev);
    } else if (k == 'D' || k == 'd' || k == 0xC4u) {
      (void)bs_asm_chain_load("DHCP", 4u, dev);
    } else if (k == 'P' || k == 'p' || k == 0xD0u) {
      (void)bs_asm_chain_load("PROTOCOLS", 9u, dev);
    }
    bs_asm_wait_vblank();
  }

  if (bs_asm_chain_load(name, nlen, dev) == 0u && target != BS_BOOT_TARGET_40) {
    (void)bs_asm_chain_load("BREADSURF", 9u, dev);
  }
  return 0;
}
