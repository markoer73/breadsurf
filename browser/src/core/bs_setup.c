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

#include "breadsurf/bs_setup.h"

#include <string.h>

static uint8_t has_extmem(const bs_hw_profile_t *hw) {
  return (hw->extmem_type != BS_EXTMEM_NONE && hw->extmem_kb >= 128u) ? 1u : 0u;
}

static uint8_t has_fast_offload(const bs_hw_profile_t *hw, uint8_t eff_cols) {
  if (hw->has_cart_rom != 0u || has_extmem(hw) != 0u) {
    return 1u;
  }
  if (eff_cols == BS_COLS_VDC && hw->vdc_available != 0u) {
    return 1u;
  }
  return 0u;
}

uint8_t bs_setup_max_tabs(const bs_hw_profile_t *hw, uint8_t cols) {
  uint8_t eff_cols = (cols == BS_COLS_VDC && hw->vdc_available == 0u)
                         ? BS_COLS_80
                         : cols;
  if (eff_cols == BS_COLS_VDC) {
    if (has_extmem(hw) != 0u) {
      return 8u;
    }
    return (hw->vdc_vram_kb == BS_VDC_VRAM_64K) ? 6u : 4u;
  }
  if (has_extmem(hw) == 0u) {
    /* Barebone 64K: 1 tab default, up to 2 if trading off optional features. */
    return 2u;
  }
  {
    uint16_t slots = (uint16_t)(hw->extmem_kb >> 5); /* 32 KiB per slot */
    uint8_t cap;
    if (slots >= 8u) {
      --slots; /* Reserve top slot for Tier-1 cookie spill */
    }
    if (slots <= 4u) {
      cap = 2u;
    } else if (slots <= 8u) {
      cap = 4u;
    } else if (slots <= 16u) {
      cap = 6u;
    } else {
      cap = 8u;
    }
    if (eff_cols == BS_COLS_40 && cap > 4u) {
      cap = 4u; /* 40-col tab bar width cap */
    }
    return cap;
  }
}

static uint8_t detect_hw_tier(const bs_hw_profile_t *hw) {
  if (hw->ext_reu_64mb != 0u || hw->turbo_mhz >= 64u || hw->extmem_kb >= 65536u) {
    return 3u; /* Tier 3: BreadSurf Physical Cartridge (64 MB REU + 64 MHz) */
  }
  if (hw->turbo_mhz >= 20u) {
    return 2u; /* Tier 2: SuperCPU 20 MHz 65816 */
  }
  if (has_extmem(hw) != 0u || hw->vdc_available != 0u) {
    return 1u; /* Tier 1: Expanded C64 / C128 */
  }
  return 0u;   /* Tier 0: Stock 64K C64 */
}

void bs_setup_recommend_cfg(const bs_hw_profile_t *hw, bs_cfg_t *cfg) {
  uint8_t ext = has_extmem(hw);
  uint8_t tier = detect_hw_tier(hw);

  cfg->cache_overlay_split = BS_SPLIT_BALANCED;
  cfg->sid_sfx = 1u;
  cfg->vdc_mode = BS_VDC_MODE_AUTO;

  if (hw->vdc_available != 0u) {
    /* C128 VDC edition: 0 B main RAM display + 2 MHz + Bank 1. */
    cfg->cols = BS_COLS_VDC;
    cfg->tab_limit = bs_setup_max_tabs(hw, BS_COLS_VDC);
    cfg->web_flags = BS_WEB_DEFAULT;
    if (tier >= 2u) {
      cfg->web_flags |= BS_WEB_HW_JS;
      bs_cfg_set_ua_mode(cfg, BS_UA_MOBILE);
    }
    cfg->ntp_enabled =
        (hw->extmem_type == BS_EXTMEM_REU && hw->extmem_kb >= 256u) ? 1u : 0u;
    cfg->sid_music = 1u;
    cfg->module_flags = (uint8_t)(BS_MOD_AUTO_PRESET | BS_MOD_COOKIES |
                                  BS_MOD_WEB_CSS | BS_MOD_SID_MUSIC |
                                  BS_MOD_TELNET | BS_MOD_GOPHER | BS_MOD_FTP |
                                  BS_MOD_HIRES_FONTS);
    return;
  }

  if (ext == 0u) {
    /* Barebone C64 64K: clean 40-col 1-tab profile fitting comfortably. */
    cfg->cols = BS_COLS_40;
    cfg->tab_limit = 1u;
    cfg->web_flags = (uint8_t)(BS_WEB_RICHTEXT | BS_WEB_FRAMES | BS_WEB_BLINK);
    cfg->ntp_enabled = 0u;
    cfg->sid_music = 1u;
    cfg->module_flags = (uint8_t)(BS_MOD_AUTO_PRESET | BS_MOD_COOKIES |
                                  BS_MOD_SID_MUSIC | BS_MOD_TELNET);
    return;
  }

  if (hw->extmem_type == BS_EXTMEM_REU && hw->extmem_kb >= 256u) {
    /* C64 + >=256 KB REU (and Tier 2 SCPU / Tier 3 64 MB / 64 MHz Cartridge). */
    uint8_t max_t = bs_setup_max_tabs(hw, BS_COLS_80);
    cfg->cols = BS_COLS_80;
    cfg->tab_limit = (tier >= 3u) ? max_t : ((max_t > 4u) ? 4u : max_t);
    cfg->web_flags = BS_WEB_DEFAULT;
    if (tier >= 2u) {
      cfg->web_flags |= BS_WEB_HW_JS;
      bs_cfg_set_ua_mode(cfg, BS_UA_MOBILE);
    }
    /* 80-col Hi-Res map is saturated; NTP.OVL stays opt-in (boot DHCP still syncs). */
    cfg->ntp_enabled = 0u;
    cfg->sid_music = 1u;
    cfg->module_flags = (uint8_t)(BS_MOD_AUTO_PRESET | BS_MOD_COOKIES |
                                  BS_MOD_WEB_CSS | BS_MOD_SID_MUSIC |
                                  BS_MOD_GOPHER | BS_MOD_FTP |
                                  BS_MOD_HIRES_FONTS);
    return;
  }

  /* C64 + 128 KB REU or GeoRAM: 40-col multi-tab + full web + Telnet. */
  cfg->cols = BS_COLS_40;
  cfg->tab_limit = bs_setup_max_tabs(hw, BS_COLS_40);
  cfg->web_flags = BS_WEB_DEFAULT;
  cfg->ntp_enabled = 0u;
  cfg->sid_music = 1u;
  cfg->module_flags = (uint8_t)(BS_MOD_AUTO_PRESET | BS_MOD_COOKIES |
                                BS_MOD_WEB_CSS | BS_MOD_SID_MUSIC |
                                BS_MOD_TELNET | BS_MOD_GOPHER | BS_MOD_FTP);
}

void bs_setup_eval_budget(const bs_hw_profile_t *hw, const bs_cfg_t *cfg,
                          bs_budget_report_t *out) {
  uint8_t eff_cols = (cfg->cols == BS_COLS_VDC && hw->vdc_available == 0u)
                         ? BS_COLS_80
                         : cfg->cols;
  uint8_t fast = has_fast_offload(hw, eff_cols);
  uint8_t cart = hw->has_cart_rom;
  uint8_t max_t = bs_setup_max_tabs(hw, eff_cols);
  uint8_t tabs = (cfg->tab_limit == BS_TAB_LIMIT_AUTO) ? 1u : cfg->tab_limit;
  uint16_t tab_cost_each;
  uint32_t res;
  uint32_t off = 0u;
  uint16_t budget;

  memset(out, 0, sizeof(*out));
  out->max_tabs = max_t;
  out->effective_tabs = tabs;
  out->hw_tier = detect_hw_tier(hw);

  if (eff_cols == BS_COLS_VDC) {
    budget = 48896u;
    res = 32800u; /* Core Net + HTML + lightweight VDC UI */
  } else if (eff_cols == BS_COLS_80) {
    budget = 45056u;
    res = cart ? 33500u : 38250u;
  } else {
    budget = 46079u;
    res = cart ? 32200u : 36950u;
  }

  tab_cost_each = (fast != 0u) ? 150u : 534u;
  if (tabs > 1u) {
    res += (uint32_t)(tabs - 1u) * (uint32_t)tab_cost_each;
  }

  /* Granular Web Rendering features. */
  if (cfg->web_flags & BS_WEB_RICHTEXT) {
    res += cart ? 600u : 920u;
    if (cart) { off += 320u; }
  }
  if (cfg->web_flags & BS_WEB_FRAMES) {
    res += cart ? 40u : 340u;
    if (cart) { off += 340u; }
  }
  if (cfg->web_flags & BS_WEB_IMAGES) {
    res += cart ? 270u : 1120u;
    if (cart) { off += 850u; }
  }
  if (cfg->web_flags & BS_WEB_BLINK) {
    res += cart ? 40u : 220u;
    if (cart) { off += 220u; }
  }
  if (cfg->module_flags & BS_MOD_WEB_CSS) {
    if (fast) {
      res += 120u;
      off += 3900u; /* WEB.OVL + CSS.OVL offloaded to REU / Cart ROM */
    } else {
      res += 3224u;
    }
  }
  if (cfg->web_flags & BS_WEB_HW_JS) {
    if (fast) {
      res += 140u;
      off += 4400u; /* JS.OVL offloaded to REU / Cart ROM */
    } else {
      res += 4400u;
    }
  }
  if (cfg->module_flags & BS_MOD_COOKIES) {
    if (eff_cols == BS_COLS_80 && !fast) {
      res += 1650u;
    } else {
      res += 380u;
      off += 1296u;
    }
  }

  /* SID Audio features. */
  if (cfg->sid_sfx) {
    res += cart ? 200u : 480u;
    if (cart) { off += 280u; }
  }
  if (cfg->sid_music || (cfg->module_flags & BS_MOD_SID_MUSIC)) {
    res += cart ? 260u : 960u;
    if (cart) { off += 700u; }
  }

  /* Companion Protocols & I/O. */
  if (cfg->module_flags & BS_MOD_TELNET) {
    if (fast) {
      res += (eff_cols == BS_COLS_VDC || cart) ? 120u : 180u;
      off += 3980u;
    } else {
      res += 3980u;
    }
  }
  if (cfg->module_flags & BS_MOD_GOPHER) {
    if (fast) {
      res += 90u;
      off += 2400u;
    } else {
      res += 2400u;
    }
  }
  if (cfg->module_flags & BS_MOD_FTP) {
    if (fast) {
      res += 90u;
      off += 3100u;
    } else {
      res += 3100u;
    }
  }
  if (cfg->web_flags & BS_WEB_PRINT) {
    if (fast) {
      res += 60u;
      off += 1200u;
    } else {
      res += 1200u;
    }
  }
  if (cfg->ntp_enabled) {
    if (hw->extmem_type == BS_EXTMEM_REU && hw->extmem_kb >= 256u &&
        eff_cols != BS_COLS_80) {
      res += 90u;
      off += 2100u; /* NTP.OVL offloaded to REU Bank 2 ($8000) */
    } else {
      res += 2100u;
    }
  }

  out->res_budget = budget;
  out->res_used = (res > 65535u) ? 65535u : (uint16_t)res;
  out->offload_bytes = (off > 65535u) ? 65535u : (uint16_t)off;

  if (tabs > max_t || res > (uint32_t)budget) {
    out->fits = 0u;
    out->overrun_bytes = (res > (uint32_t)budget)
                             ? (uint16_t)((res - (uint32_t)budget > 65535u)
                                              ? 65535u
                                              : (res - (uint32_t)budget))
                             : 1u;
  } else {
    out->fits = 1u;
    out->overrun_bytes = 0u;
  }
}

bs_boot_target_t bs_launcher_select_target(const bs_hw_profile_t *hw,
                                           const bs_cfg_t *cfg,
                                           uint8_t cfg_found) {
  bs_cfg_t rec;
  uint8_t cols;
  if (hw == NULL) {
    return BS_BOOT_TARGET_40;
  }
  if (cfg_found != 0u && cfg != NULL) {
    cols = cfg->cols;
  } else {
    bs_cfg_defaults(&rec);
    bs_setup_recommend_cfg(hw, &rec);
    cols = rec.cols;
  }
  return bs_boot_target_for_cols(cols, hw->vdc_available);
}
