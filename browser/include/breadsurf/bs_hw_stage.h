/*
 * BreadSurf 64 - Shared Real-Hardware Overlay Stage ABI (CSS.OVL & JS.OVL)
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
 * @file bs_hw_stage.h
 * @brief Zero-BSS, stride-independent staging contract shared by web_client,
 *        CSS.OVL, and JS.OVL across both 40-col C64 and 80-col C128 VDC.
 */

#ifndef BREADSURF_BS_HW_STAGE_H
#define BREADSURF_BS_HW_STAGE_H

#include "breadsurf/bs_setup.h"

#include <stdint.h>

#define BS_HW_STAGE_MAX_IDS    6u
#define BS_HW_STAGE_ID_MAX    13u
#define BS_HW_STAGE_CSS_MAX  320u
#define BS_HW_STAGE_JS_MAX   512u
#define BS_HW_STAGE_WIN_BYTES 2304u

/** @brief Maps a sanitized HTML element id="..." to a rendered row (16 B = power of 2). */
typedef struct {
  char id[BS_HW_STAGE_ID_MAX + 1u];
  uint8_t line_idx;
  uint8_t pad;
} bs_hw_id_map_t;

/** @brief Transient page-level CSS/JS staging context passed to overlays. */
typedef struct {
  char *lines_base;        /* &doc->lines[0][0] */
  uint8_t *colors_base;    /* &doc->line_colors[0] */
  uint8_t *page_bg_ptr;    /* &doc->page_bg */
  uint8_t line_stride;     /* BS_PAGE_COLS + 1u (39 on 40c, 79 on C128 VDC) */
  uint8_t max_lines;       /* BS_PAGE_MAX_LINES */
  bs_hw_profile_t hw;
  uint16_t viewport_px;
  uint16_t css_len;
  uint16_t js_len;
  uint8_t id_count;
  uint8_t applied_flags;   /* bit 0 = CSS.OVL ran, bit 1 = JS.OVL ran */
  bs_hw_id_map_t ids[BS_HW_STAGE_MAX_IDS];
  char css_buf[BS_HW_STAGE_CSS_MAX + 1u];
  char js_buf[BS_HW_STAGE_JS_MAX + 1u];
} bs_hw_stage_t;

#endif /* BREADSURF_BS_HW_STAGE_H */
