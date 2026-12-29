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
 * @file web_ovl.c
 * @brief WEB.OVL ($6800-$87FF) entry dispatch table packaged in "BSOV" container.
 */

#include "breadsurf/web_m4.h"

#include <stdint.h>

typedef struct {
  uint8_t magic[4];
  uint8_t version;
  uint8_t ovl_id;
  uint8_t (*css_parse_color)(const char *val, uint8_t *out_c64_color);
  uint8_t (*css_parse_inline_style)(const char *style_attr,
                                    uint8_t *out_fg, uint8_t *has_fg,
                                    uint8_t *out_bg, uint8_t *has_bg);
  uint8_t (*blink_visible)(uint16_t frame_tick);
  void (*marquee_slice)(const char *text, uint16_t frame_tick, uint8_t width,
                        char *out_buf, uint8_t out_max);
  const char *(*img_accept_header)(bs_img_mode_t mode);
  uint8_t (*img_validate_payload)(bs_img_mode_t mode, const uint8_t *data,
                                  uint16_t len);
} bs_web_ovl_table_t;

__attribute__((section(".ovl_header"), used))
const bs_web_ovl_table_t g_web_ovl_table = {
  {'W', 'O', 'V', 'L'},
  1u,
  0u, /* BS_OVL_WEB */
  bs_css_parse_color,
  bs_css_parse_inline_style,
  bs_blink_visible,
  bs_marquee_slice,
  bs_img_accept_header,
  bs_img_validate_payload
};
