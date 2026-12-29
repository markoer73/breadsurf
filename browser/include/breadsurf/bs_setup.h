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
 * @file bs_setup.h
 * @brief Hardware-aware optimal configuration recommender and live memory
 *        budget validator used by on-demand SETUP.PRG and first-boot DHCP.PRG.
 */

#ifndef BREADSURF_BS_SETUP_H
#define BREADSURF_BS_SETUP_H

#include "breadsurf/bs_cfg.h"
#include "breadsurf/c128_vdc.h"
#include "breadsurf/extmem.h"

#include <stdint.h>

/** @brief Detected host Commodore hardware profile. */
typedef struct {
  uint8_t vdc_available;  /**< 1 if MOS 8563/8568 VDC detected at $D600/$D601. */
  uint8_t vdc_vram_kb;    /**< BS_VDC_VRAM_16K or BS_VDC_VRAM_64K when VDC present. */
  uint8_t extmem_type;    /**< BS_EXTMEM_NONE / BS_EXTMEM_REU / BS_EXTMEM_GEORAM. */
  uint32_t extmem_kb;     /**< Detected REU/GeoRAM size in KiB (up to 65536 = 64 MB). */
  uint8_t has_cart_rom;   /**< 1 if running from M7 Magic Desk Cartridge ROM. */
  uint8_t ext_reu_64mb;   /**< 1 if $DF0B 64 MB Extended REU detected. */
  uint8_t turbo_mhz;      /**< Detected clock tier: 1, 2, 20 (SCPU), or 64 (Cart). */
} bs_hw_profile_t;

/** @brief Result of evaluating a candidate BREADSURF.CFG against hardware RAM. */
typedef struct {
  uint16_t res_used;       /**< Estimated resident main RAM footprint (bytes). */
  uint16_t res_budget;     /**< Platform resident RAM budget ceiling (bytes). */
  uint16_t offload_bytes;  /**< Bytes offloaded to REU / Bank 1 / Cartridge ROM. */
  uint16_t overrun_bytes;  /**< Bytes over budget (0 when fits == 1). */
  uint8_t max_tabs;        /**< Hardware maximum open tabs for this config. */
  uint8_t effective_tabs;  /**< Clamped active tab count evaluated. */
  uint8_t hw_tier;         /**< 0=Stock 64K, 1=REU/C128, 2=SCPU 20MHz, 3=64MB/64MHz Cart. */
  uint8_t fits;            /**< 1 if valid & safe to save; 0 blocks save. */
} bs_budget_report_t;

/** @brief Return the hardware maximum open tabs for @p hw and @p cols. */
uint8_t bs_setup_max_tabs(const bs_hw_profile_t *hw, uint8_t cols);

/**
 * @brief Populate @p cfg with the optimal in-budget preset for @p hw.
 *
 * Preserves existing network IP/DNS/mode settings while updating display
 * edition, VDC mode, tab limit, granular web/audio/protocol toggles, and
 * cache/overlay split to fit cleanly on the detected machine.
 */
void bs_setup_recommend_cfg(const bs_hw_profile_t *hw, bs_cfg_t *cfg);

/**
 * @brief Evaluate exact resident + offloaded footprint for @p cfg on @p hw.
 *
 * Sets @p out->fits = 1 iff resident usage <= platform budget and tab_limit
 * <= hardware max_tabs. SETUP.PRG refuses to save when out->fits == 0.
 */
void bs_setup_eval_budget(const bs_hw_profile_t *hw, const bs_cfg_t *cfg,
                          bs_budget_report_t *out);

/**
 * @brief Select the optimal BreadSurf PRG target for LAUNCHER.PRG.
 *
 * Honors @p cfg->cols when @p cfg_found != 0 (safely degrading cols=128 to
 * BREADSURF80 if no VDC is present); otherwise auto-recommends based on @p hw.
 */
bs_boot_target_t bs_launcher_select_target(const bs_hw_profile_t *hw,
                                           const bs_cfg_t *cfg,
                                           uint8_t cfg_found);

#endif /* BREADSURF_BS_SETUP_H */
