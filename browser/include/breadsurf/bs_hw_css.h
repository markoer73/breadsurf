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
 * @file bs_hw_css.h
 * @brief Real-hardware on-Commodore CSS cascade & @media evaluator packaged
 *        into "BSOV" overlay CSS.OVL (id=5, <= 8 KiB) for Tier 1+ machines
 *        (REU/GeoRAM/C128 Bank 1/SCPU/BreadSurf 64 MB Cartridge).
 */

#ifndef BREADSURF_BS_HW_CSS_H
#define BREADSURF_BS_HW_CSS_H

#include <stdint.h>

#define BS_HW_CSS_MAX_RULES  48u
#define BS_HW_CSS_NAME_MAX   20u

/** @brief Resolved visual styling properties for one HTML element on C64/C128. */
typedef struct {
  uint8_t hidden;    /**< 1 = display:none / visibility:hidden */
  uint8_t unhide;    /**< 1 = explicit display:block/inline overrides hidden */
  uint8_t bold;      /**< 1 = font-weight >= 600 / bold */
  uint8_t italic;    /**< 1 = font-style: italic/oblique */
  uint8_t underline; /**< 1 = text-decoration: underline */
  uint8_t strike;    /**< 1 = text-decoration: line-through */
  uint8_t has_fg;    /**< 1 = fg_color is valid (0..15 VIC-II palette) */
  uint8_t fg_color;
  uint8_t has_bg;    /**< 1 = bg_color is valid (0..15 VIC-II palette) */
  uint8_t bg_color;
} bs_hw_css_props_t;

/** @brief Single parsed CSS selector rule in fixed RAM (zero malloc). */
typedef struct {
  uint8_t sel_kind; /**< 0=tag, 1=.class, 2=#id */
  char name[BS_HW_CSS_NAME_MAX];
  bs_hw_css_props_t props;
} bs_hw_css_rule_t;

/** @brief Bounded on-Commodore stylesheet state. */
typedef struct {
  uint16_t viewport_px;
  uint8_t max_rules;
  uint8_t rule_count;
  bs_hw_css_rule_t rules[BS_HW_CSS_MAX_RULES];
} bs_hw_css_sheet_t;

/** @brief Initialize stylesheet with virtual viewport width (e.g. 390px mobile). */
void bs_hw_css_init(bs_hw_css_sheet_t *sheet, uint16_t viewport_px,
                    uint8_t max_rules);

/**
 * @brief Parse raw CSS bytes directly on the 6510/65816 CPU.
 *
 * Strips comments (unterminated-safe), evaluates @media (max-width/min-width),
 * and clamps strictly to max_rules (BTM-002 / STRIDE TB5 safe).
 */
void bs_hw_css_parse(bs_hw_css_sheet_t *sheet, const char *css, uint16_t len);

/**
 * @brief Evaluate cascade for an element's tag, id, and space-separated classes.
 */
void bs_hw_css_match(const bs_hw_css_sheet_t *sheet, const char *tag,
                     const char *id, const char *class_attr,
                     bs_hw_css_props_t *out);

/** @brief Map CSS named color or #RGB/#RRGGBB hex into VIC-II 0..15 color (0xFF if unknown). */
uint8_t bs_hw_css_parse_color(const char *val);

#endif /* BREADSURF_BS_HW_CSS_H */
